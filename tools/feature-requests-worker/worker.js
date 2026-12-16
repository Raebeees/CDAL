const MAX_BODY_BYTES = 16384;
const RATE_LIMIT_WINDOW_HOURS = 24;
const RATE_LIMIT_MAX_REQUESTS = 5;
const TURNSTILE_ACTION = "submit_feature_request";
const TURNSTILE_VERIFY_URL = "https://challenges.cloudflare.com/turnstile/v0/siteverify";

const PUBLIC_STATUSES = new Set(["accepted", "planned", "shipped"]);
const ALL_STATUSES = new Set(["pending", "accepted", "planned", "shipped", "declined"]);
const MOD_KEY_RE = /^[a-z0-9][a-z0-9-]{1,63}$/;
const REQUEST_ID_RE = /^[A-Za-z0-9_-]{8,64}$/;

class HttpError extends Error {
  constructor(status, message) {
    super(message);
    this.status = status;
  }
}

function parseCsvSet(raw) {
  return new Set(
    String(raw || "")
      .split(",")
      .map((s) => s.trim())
      .filter(Boolean)
  );
}

function corsHeaders(request, env) {
  const origin = request.headers.get("Origin");
  const allowed = parseCsvSet(env.ALLOWED_ORIGINS);
  const headers = {
    "Vary": "Origin",
    "X-Content-Type-Options": "nosniff",
    "Cache-Control": "no-store",
  };
  if (origin && allowed.has(origin)) {
    headers["Access-Control-Allow-Origin"] = origin;
    headers["Access-Control-Allow-Methods"] = "GET, POST, PATCH, DELETE, OPTIONS";
    headers["Access-Control-Allow-Headers"] = "Content-Type, Authorization";
    headers["Access-Control-Max-Age"] = "86400";
  }
  return headers;
}

function jsonResponse(request, env, payload, status = 200) {
  return new Response(JSON.stringify(payload), {
    status,
    headers: {
      "Content-Type": "application/json; charset=utf-8",
      ...corsHeaders(request, env),
    },
  });
}

async function readJsonBody(request) {
  const contentLength = request.headers.get("Content-Length");
  if (contentLength !== null) {
    const parsedLength = Number(contentLength);
    if (!Number.isFinite(parsedLength) || parsedLength < 0) {
      throw new HttpError(400, "Invalid Content-Length header.");
    }
    if (parsedLength > MAX_BODY_BYTES) {
      throw new HttpError(413, "Request payload is too large.");
    }
  }

  if (!request.body) {
    throw new HttpError(400, "Request body is required.");
  }

  const reader = request.body.getReader();
  const chunks = [];
  let totalBytes = 0;

  while (true) {
    const { done, value } = await reader.read();
    if (done) break;
    if (value) {
      totalBytes += value.byteLength;
      if (totalBytes > MAX_BODY_BYTES) {
        await reader.cancel().catch(() => {});
        throw new HttpError(413, "Request payload exceeds 16 KB limit.");
      }
      chunks.push(value);
    }
  }

  const combined = new Uint8Array(totalBytes);
  let offset = 0;
  for (const chunk of chunks) {
    combined.set(chunk, offset);
    offset += chunk.byteLength;
  }

  let data;
  try {
    const text = new TextDecoder("utf-8", { fatal: true }).decode(combined);
    data = JSON.parse(text);
  } catch {
    throw new HttpError(400, "Request body must be valid UTF-8 JSON.");
  }

  if (!data || typeof data !== "object" || Array.isArray(data)) {
    throw new HttpError(400, "Request body must be a JSON object.");
  }
  return data;
}

function normalizeIpv6Prefix64(ip) {
  const zoneIdx = ip.indexOf("%");
  const clean = (zoneIdx >= 0 ? ip.slice(0, zoneIdx) : ip).toLowerCase();
  const halves = clean.split("::");
  if (halves.length > 2) return clean;
  const left = halves[0] ? halves[0].split(":").filter(Boolean) : [];
  const right = halves.length === 2 && halves[1] ? halves[1].split(":").filter(Boolean) : [];
  const missing = 8 - (left.length + right.length);
  if (missing < 0) return clean;
  const full = [
    ...left,
    ...new Array(halves.length === 2 ? missing : 0).fill("0"),
    ...right,
  ];
  if (full.length !== 8) return clean;
  return full.slice(0, 4).map((part) => part.padStart(4, "0")).join(":") + "::/64";
}

function normalizeClientIp(ip) {
  const raw = String(ip || "").trim();
  if (!raw) return "unknown";
  if (raw.includes(":")) {
    return normalizeIpv6Prefix64(raw);
  }
  return raw;
}

async function sha256Hex(input) {
  const digest = await crypto.subtle.digest("SHA-256", new TextEncoder().encode(input));
  return Array.from(new Uint8Array(digest), (b) => b.toString(16).padStart(2, "0")).join("");
}

async function computeActorHash(request, env) {
  const salt = String(env.VOTER_SALT || "").trim();
  if (!salt) {
    throw new HttpError(500, "Server voter configuration is incomplete.");
  }
  const clientIp = normalizeClientIp(request.headers.get("CF-Connecting-IP"));
  return sha256Hex(`${salt}:ip:${clientIp}`);
}

async function timingSafeTokenEqual(provided, expected) {
  if (!provided || !expected) return false;
  const encoder = new TextEncoder();
  const [a, b] = await Promise.all([
    crypto.subtle.digest("SHA-256", encoder.encode(provided)),
    crypto.subtle.digest("SHA-256", encoder.encode(expected)),
  ]);
  return crypto.subtle.timingSafeEqual(new Uint8Array(a), new Uint8Array(b));
}

async function requireAdmin(request, env) {
  const expected = String(env.ADMIN_TOKEN || "").trim();
  if (!expected) {
    throw new HttpError(500, "Server admin configuration is incomplete.");
  }
  const auth = request.headers.get("Authorization") || "";
  const match = /^Bearer\s+(.+)$/i.exec(auth.trim());
  let provided = match ? match[1].trim() : "";
  if (/^Bearer\s+/i.test(provided)) {
    provided = provided.replace(/^Bearer\s+/i, "").trim();
  }
  const ok = await timingSafeTokenEqual(provided, expected);
  if (!ok) {
    console.log(JSON.stringify({
      message: "admin auth rejected",
      provided_len: provided.length,
      expected_len: expected.length,
    }));
    throw new HttpError(401, "Unauthorized.");
  }
}

async function verifyTurnstile(token, clientIp, env) {
  const secret = String(env.TURNSTILE_SECRET || "").trim();
  const expectedHostnames = parseCsvSet(env.TURNSTILE_HOSTNAMES);
  if (!secret || expectedHostnames.size === 0) {
    throw new HttpError(500, "Turnstile verification is not configured.");
  }
  if (typeof token !== "string" || token.length === 0 || token.length > 2048) {
    throw new HttpError(403, "Turnstile verification is required.");
  }

  let result;
  try {
    const form = new URLSearchParams({
      secret,
      response: token,
    });
    if (clientIp) {
      form.set("remoteip", clientIp);
    }
    const resp = await fetch(TURNSTILE_VERIFY_URL, {
      method: "POST",
      headers: { "Content-Type": "application/x-www-form-urlencoded" },
      signal: AbortSignal.timeout(10_000),
      body: form,
    });
    if (!resp.ok) {
      throw new Error(`Turnstile HTTP ${resp.status}`);
    }
    result = await resp.json();
  } catch (err) {
    console.error(JSON.stringify({
      message: "turnstile siteverify failed",
      error: err instanceof Error ? err.message : String(err),
    }));
    throw new HttpError(403, "Turnstile verification failed.");
  }

  if (
    !result ||
    result.success !== true ||
    result.action !== TURNSTILE_ACTION ||
    !expectedHostnames.has(String(result.hostname || ""))
  ) {
    console.log(JSON.stringify({
      message: "turnstile verification rejected",
      success: Boolean(result && result.success),
      action: result ? result.action : null,
      hostname: result ? result.hostname : null,
    }));
    throw new HttpError(403, "Turnstile verification was rejected.");
  }
}

function validateModKey(value) {
  const clean = typeof value === "string" ? value.trim() : "";
  if (!MOD_KEY_RE.test(clean)) {
    throw new HttpError(400, "Invalid mod_key.");
  }
  return clean;
}

function validateTitle(value) {
  const clean = typeof value === "string" ? value.trim() : "";
  if (clean.length < 5 || clean.length > 120) {
    throw new HttpError(400, "Title must be between 5 and 120 characters.");
  }
  return clean;
}

function validateDescription(value) {
  const clean = typeof value === "string" ? value.trim() : "";
  if (clean.length < 10 || clean.length > 1000) {
    throw new HttpError(400, "Description must be between 10 and 1000 characters.");
  }
  return clean;
}

function validateRequester(value) {
  if (value === undefined || value === null) return "Anonymous Player";
  if (typeof value !== "string") {
    throw new HttpError(400, "Requester must be a string.");
  }
  const clean = value.trim();
  if (clean.length > 48) {
    throw new HttpError(400, "Requester name must be 48 characters or fewer.");
  }
  return clean || "Anonymous Player";
}

function validateMaintainerNote(value) {
  if (value === undefined || value === null) return "";
  if (typeof value !== "string") {
    throw new HttpError(400, "Maintainer note must be a string.");
  }
  const clean = value.trim();
  if (clean.length > 500) {
    throw new HttpError(400, "Maintainer note must be 500 characters or fewer.");
  }
  return clean;
}

function serializeRequest(row) {
  return {
    id: row.id,
    mod_key: row.mod_key,
    title: row.title,
    description: row.description,
    requester: row.requester,
    status: row.status,
    maintainer_note: row.maintainer_note,
    vote_count: Number(row.vote_count || 0),
    created_at: row.created_at,
    updated_at: row.updated_at,
  };
}

async function notifyDiscord(env, reqRecord) {
  const webhookUrl = String(env.DISCORD_WEBHOOK_URL || "").trim();
  if (!webhookUrl) return;
  try {
    const excerpt = reqRecord.description.length > 260
      ? reqRecord.description.slice(0, 257) + "..."
      : reqRecord.description;
    const resp = await fetch(webhookUrl, {
      method: "POST",
      headers: { "Content-Type": "application/json" },
      signal: AbortSignal.timeout(8_000),
      body: JSON.stringify({
        embeds: [
          {
            title: `New Feature Request: ${reqRecord.title}`,
            description: excerpt,
            color: 0xd7263d,
            fields: [
              { name: "Mod", value: reqRecord.mod_key, inline: true },
              { name: "Requester", value: reqRecord.requester, inline: true },
              { name: "Moderation", value: "https://cdal-dev.github.io/status/requests.html?admin", inline: false },
            ],
            timestamp: reqRecord.created_at,
          },
        ],
      }),
    });
    if (!resp.ok) {
      console.error(JSON.stringify({ message: "discord webhook non-ok", status: resp.status }));
    }
  } catch (err) {
    console.error(JSON.stringify({
      message: "discord webhook failed",
      error: err instanceof Error ? err.message : String(err),
    }));
  }
}

async function handleGetPublicRequests(request, env, url) {
  const modFilter = url.searchParams.get("mod");
  const statusFilter = url.searchParams.get("status");

  if (modFilter !== null && modFilter !== "" && !MOD_KEY_RE.test(modFilter.trim())) {
    throw new HttpError(400, "Invalid mod filter.");
  }
  if (statusFilter !== null && statusFilter !== "" && !PUBLIC_STATUSES.has(statusFilter.trim())) {
    throw new HttpError(400, "Invalid public status filter.");
  }

  const clauses = [];
  const params = [];

  if (statusFilter && statusFilter.trim()) {
    clauses.push("status = ?");
    params.push(statusFilter.trim());
  } else {
    clauses.push("status IN ('accepted', 'planned', 'shipped')");
  }

  if (modFilter && modFilter.trim()) {
    clauses.push("mod_key = ?");
    params.push(modFilter.trim());
  }

  const sql =
    "SELECT id, mod_key, title, description, requester, status, maintainer_note, vote_count, created_at, updated_at " +
    `FROM requests WHERE ${clauses.join(" AND ")} ORDER BY vote_count DESC, created_at DESC LIMIT 250`;

  const voterHash = await computeActorHash(request, env);
  const [reqRows, voteRows] = await Promise.all([
    env.DB.prepare(sql).bind(...params).all(),
    env.DB.prepare(
      "SELECT v.request_id FROM votes v JOIN requests r ON r.id = v.request_id " +
      "WHERE v.voter_hash = ? AND r.status IN ('accepted', 'planned', 'shipped')"
    ).bind(voterHash).all(),
  ]);

  return jsonResponse(request, env, {
    ok: true,
    requests: (reqRows.results || []).map(serializeRequest),
    voted_ids: (voteRows.results || []).map((row) => row.request_id),
  });
}

async function handleCreatePublicRequest(request, env, ctx) {
  const body = await readJsonBody(request);
  const modKey = validateModKey(body.mod_key);
  const title = validateTitle(body.title);
  const description = validateDescription(body.description);
  const requester = validateRequester(body.requester);
  const turnstileToken = body.turnstile_token ?? body["cf-turnstile-response"];
  const rawIp = request.headers.get("CF-Connecting-IP") || "";

  await verifyTurnstile(turnstileToken, rawIp, env);

  const submitterHash = await computeActorHash(request, env);
  const windowStart = new Date(Date.now() - RATE_LIMIT_WINDOW_HOURS * 3600 * 1000).toISOString();
  const recent = await env.DB.prepare(
    "SELECT COUNT(*) AS cnt FROM requests WHERE submitter_hash = ? AND created_at >= ?"
  ).bind(submitterHash, windowStart).first();

  if (Number(recent?.cnt || 0) >= RATE_LIMIT_MAX_REQUESTS) {
    throw new HttpError(429, "Submission limit reached. Please try again later.");
  }

  const now = new Date().toISOString();
  const id = crypto.randomUUID();
  await env.DB.prepare(
    "INSERT INTO requests (id, mod_key, title, description, requester, status, maintainer_note, vote_count, submitter_hash, created_at, updated_at) " +
    "VALUES (?, ?, ?, ?, ?, 'pending', '', 0, ?, ?, ?)"
  ).bind(id, modKey, title, description, requester, submitterHash, now, now).run();

  ctx.waitUntil(notifyDiscord(env, {
    id,
    mod_key: modKey,
    title,
    description,
    requester,
    created_at: now,
  }));

  console.log(JSON.stringify({ message: "request submitted", id, mod_key: modKey }));
  return jsonResponse(request, env, { ok: true, id, status: "pending" }, 201);
}

async function handleVote(request, env, requestId) {
  if (!REQUEST_ID_RE.test(requestId)) {
    throw new HttpError(400, "Invalid request ID.");
  }
  const existing = await env.DB.prepare(
    "SELECT id, status, vote_count FROM requests WHERE id = ?"
  ).bind(requestId).first();

  if (!existing || !PUBLIC_STATUSES.has(existing.status)) {
    throw new HttpError(404, "Request not found.");
  }
  if (existing.status === "shipped") {
    throw new HttpError(409, "Voting is closed for shipped requests.");
  }

  const voterHash = await computeActorHash(request, env);
  const del = await env.DB.prepare(
    "DELETE FROM votes WHERE request_id = ? AND voter_hash = ?"
  ).bind(requestId, voterHash).run();

  let voted;
  if ((del.meta?.changes || 0) > 0) {
    await env.DB.prepare(
      "UPDATE requests SET vote_count = MAX(0, vote_count - 1) WHERE id = ?"
    ).bind(requestId).run();
    voted = false;
  } else {
    const now = new Date().toISOString();
    const ins = await env.DB.prepare(
      "INSERT OR IGNORE INTO votes (request_id, voter_hash, created_at) VALUES (?, ?, ?)"
    ).bind(requestId, voterHash, now).run();
    if ((ins.meta?.changes || 0) > 0) {
      await env.DB.prepare(
        "UPDATE requests SET vote_count = vote_count + 1 WHERE id = ?"
      ).bind(requestId).run();
    }
    voted = true;
  }

  const updated = await env.DB.prepare(
    "SELECT vote_count FROM requests WHERE id = ?"
  ).bind(requestId).first();

  return jsonResponse(request, env, {
    ok: true,
    id: requestId,
    voted,
    vote_count: Number(updated?.vote_count || 0),
  });
}

async function handleAdminList(request, env) {
  await requireAdmin(request, env);
  const rows = await env.DB.prepare(
    "SELECT id, mod_key, title, description, requester, status, maintainer_note, vote_count, created_at, updated_at " +
    "FROM requests ORDER BY created_at DESC LIMIT 500"
  ).all();

  const list = (rows.results || []).map(serializeRequest);
  const counts = { pending: 0, accepted: 0, planned: 0, shipped: 0, declined: 0 };
  for (const item of list) {
    if (Object.prototype.hasOwnProperty.call(counts, item.status)) {
      counts[item.status] += 1;
    }
  }

  return jsonResponse(request, env, { ok: true, requests: list, counts });
}

async function handleAdminCreate(request, env) {
  await requireAdmin(request, env);
  const body = await readJsonBody(request);
  const modKey = validateModKey(body.mod_key);
  const title = validateTitle(body.title);
  const description = validateDescription(body.description);
  const requester = validateRequester(body.requester);
  const maintainerNote = validateMaintainerNote(body.maintainer_note);
  const status = body.status === undefined ? "pending" : String(body.status).trim();
  if (!ALL_STATUSES.has(status)) {
    throw new HttpError(400, "Invalid status.");
  }

  const now = new Date().toISOString();
  const id = crypto.randomUUID();
  await env.DB.prepare(
    "INSERT INTO requests (id, mod_key, title, description, requester, status, maintainer_note, vote_count, submitter_hash, created_at, updated_at) " +
    "VALUES (?, ?, ?, ?, ?, ?, ?, 0, 'admin', ?, ?)"
  ).bind(id, modKey, title, description, requester, status, maintainerNote, now, now).run();

  const row = await env.DB.prepare(
    "SELECT id, mod_key, title, description, requester, status, maintainer_note, vote_count, created_at, updated_at FROM requests WHERE id = ?"
  ).bind(id).first();

  return jsonResponse(request, env, { ok: true, request: serializeRequest(row) }, 201);
}

async function handleAdminPatch(request, env, requestId) {
  await requireAdmin(request, env);
  if (!REQUEST_ID_RE.test(requestId)) {
    throw new HttpError(400, "Invalid request ID.");
  }

  const existing = await env.DB.prepare(
    "SELECT id, mod_key, title, description, requester, status, maintainer_note, vote_count, created_at, updated_at FROM requests WHERE id = ?"
  ).bind(requestId).first();
  if (!existing) {
    throw new HttpError(404, "Request not found.");
  }

  const body = await readJsonBody(request);
  const nextModKey = body.mod_key !== undefined ? validateModKey(body.mod_key) : existing.mod_key;
  const nextTitle = body.title !== undefined ? validateTitle(body.title) : existing.title;
  const nextDescription = body.description !== undefined ? validateDescription(body.description) : existing.description;
  const nextNote = body.maintainer_note !== undefined ? validateMaintainerNote(body.maintainer_note) : existing.maintainer_note;
  let nextStatus = existing.status;
  if (body.status !== undefined) {
    nextStatus = String(body.status).trim();
    if (!ALL_STATUSES.has(nextStatus)) {
      throw new HttpError(400, "Invalid status.");
    }
  }

  const now = new Date().toISOString();
  await env.DB.prepare(
    "UPDATE requests SET mod_key = ?, title = ?, description = ?, status = ?, maintainer_note = ?, updated_at = ? WHERE id = ?"
  ).bind(nextModKey, nextTitle, nextDescription, nextStatus, nextNote, now, requestId).run();

  const updated = await env.DB.prepare(
    "SELECT id, mod_key, title, description, requester, status, maintainer_note, vote_count, created_at, updated_at FROM requests WHERE id = ?"
  ).bind(requestId).first();

  return jsonResponse(request, env, { ok: true, request: serializeRequest(updated) });
}

async function handleAdminDelete(request, env, requestId) {
  await requireAdmin(request, env);
  if (!REQUEST_ID_RE.test(requestId)) {
    throw new HttpError(400, "Invalid request ID.");
  }
  const res = await env.DB.prepare("DELETE FROM requests WHERE id = ?").bind(requestId).run();
  if ((res.meta?.changes || 0) === 0) {
    throw new HttpError(404, "Request not found.");
  }
  return jsonResponse(request, env, { ok: true, deleted: requestId });
}

export default {
  async fetch(request, env, ctx) {
    const url = new URL(request.url);
    const path = url.pathname;
    const method = request.method.toUpperCase();

    if (method === "OPTIONS") {
      return new Response(null, { status: 204, headers: corsHeaders(request, env) });
    }

    try {
      if (method === "GET" && path === "/api/health") {
        return jsonResponse(request, env, { ok: true, service: "cdal-feature-requests" });
      }
      if (method === "GET" && path === "/api/requests") {
        return await handleGetPublicRequests(request, env, url);
      }
      if (method === "POST" && path === "/api/requests") {
        return await handleCreatePublicRequest(request, env, ctx);
      }
      const voteMatch = /^\/api\/requests\/([^/]+)\/vote$/.exec(path);
      if (method === "POST" && voteMatch) {
        return await handleVote(request, env, decodeURIComponent(voteMatch[1]));
      }
      if (method === "GET" && path === "/api/admin/requests") {
        return await handleAdminList(request, env);
      }
      if (method === "POST" && path === "/api/admin/requests") {
        return await handleAdminCreate(request, env);
      }
      const adminItemMatch = /^\/api\/admin\/requests\/([^/]+)$/.exec(path);
      if (adminItemMatch) {
        const id = decodeURIComponent(adminItemMatch[1]);
        if (method === "PATCH") return await handleAdminPatch(request, env, id);
        if (method === "DELETE") return await handleAdminDelete(request, env, id);
      }
      return jsonResponse(request, env, { ok: false, error: "Not found." }, 404);
    } catch (err) {
      if (err instanceof HttpError) {
        return jsonResponse(request, env, { ok: false, error: err.message }, err.status);
      }
      console.error(JSON.stringify({
        message: "unhandled request error",
        method,
        path,
        error: err instanceof Error ? err.message : String(err),
      }));
      return jsonResponse(request, env, { ok: false, error: "Internal server error." }, 500);
    }
  },
};
