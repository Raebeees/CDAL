CREATE TABLE IF NOT EXISTS requests (
  id TEXT PRIMARY KEY,
  mod_key TEXT NOT NULL,
  title TEXT NOT NULL,
  description TEXT NOT NULL,
  requester TEXT NOT NULL DEFAULT 'Anonymous Player',
  status TEXT NOT NULL DEFAULT 'pending' CHECK (status IN ('pending', 'accepted', 'planned', 'shipped', 'declined')),
  maintainer_note TEXT NOT NULL DEFAULT '',
  vote_count INTEGER NOT NULL DEFAULT 0,
  submitter_hash TEXT NOT NULL DEFAULT '',
  created_at TEXT NOT NULL,
  updated_at TEXT NOT NULL
);

CREATE INDEX IF NOT EXISTS idx_requests_status_votes
  ON requests(status, vote_count DESC, created_at DESC);

CREATE INDEX IF NOT EXISTS idx_requests_mod_status
  ON requests(mod_key, status);

CREATE INDEX IF NOT EXISTS idx_requests_rate
  ON requests(submitter_hash, created_at);

CREATE TABLE IF NOT EXISTS votes (
  request_id TEXT NOT NULL,
  voter_hash TEXT NOT NULL,
  created_at TEXT NOT NULL,
  PRIMARY KEY (request_id, voter_hash),
  FOREIGN KEY (request_id) REFERENCES requests(id) ON DELETE CASCADE
);

CREATE INDEX IF NOT EXISTS idx_votes_voter
  ON votes(voter_hash);
