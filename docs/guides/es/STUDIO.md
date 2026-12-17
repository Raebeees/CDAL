<!-- translated from STUDIO.md @ c9b7d434 -->
# CDAL Studio: porta o empieza un mod en una sola ventana

> Esta página se tradujo automáticamente. La [versión en inglés](../STUDIO.md) es la referencia; avisa de un error en #porting-help en el Discord de CDAL. Las páginas enlazadas están en inglés, salvo las marcadas en español.

CDAL Studio es una aplicación de escritorio para jugadores y autores de mods. Los jugadores instalan, actualizan y comprueban CDAL en la [vista de jugador](#vista-de-jugador). Para los autores tiene un [modo básico](#modo-básico-y-avanzado) con tres opciones: portar tu mod con tu agente de IA, pedir al mantenedor que lo porte o inscribir un mod que ya usa CDAL. Hace lo mismo que [AGENTS.md](../../../AGENTS.md), [PORTING.md](../../agents/PORTING.md), [ENROLL.md](ENROLL.md) (en español) y el análisis de port, todo en un solo sitio, sin Python ni terminal.

Es software en Public Beta. Nada de lo que hace cambia el código de tu mod: lee el código y escribe archivos nuevos a su lado, y solo cuando pulsas un botón.

También hay una versión de línea de comandos, `cdal-studio`, con las mismas comprobaciones. Los agentes de IA de programación y los scripts pueden usarla ([La línea de comandos](#la-línea-de-comandos)).

## Instalar

1. Abre la página de [versiones](https://github.com/cdal-dev/CDAL/releases) de CDAL y descarga `CDAL-Studio-<version>-setup.exe` de la versión más reciente. Las versiones desde la 0.7.1 lo incluyen; para la 0.7.0 y anteriores, compila Studio tú mismo como se explica abajo.
2. Ejecútalo. Instala Studio solo para tu usuario de Windows, así que no necesita permisos de administrador, y lo añade al menú Inicio. Deja la carpeta que propone: nada de Studio va en la carpeta del juego, y Configuración avisa cuando está ahí.
3. El instalador aún no está firmado, así que Windows puede decir «Windows protegió su PC». Haz clic en **Más información** y luego en **Ejecutar de todas formas**. Para comprobar el archivo antes, compara `Get-FileHash CDAL-Studio-<version>-setup.exe` en PowerShell con su línea en el `SHA256SUMS.txt` de la versión.

Dónde va cada descarga:

| Descarga | Dónde | Qué es |
|---|---|---|
| `CDAL-<version>.zip` | Descomprímelo en el `bin64` del juego | `cdal.dll` y la carpeta `CDAL`: lo mismo que instalan los jugadores |
| `CDAL-BSX-<version>.zip` | Descomprímelo en el `bin64` del juego, solo para plugins de BSX y scripts de Lua | `BSX.asi` y la carpeta `BSX` |
| `CDAL-SDK-<version>.zip` | Descomprímelo en una carpeta propia **fuera del juego**, como `C:\CDAL-SDK`, y luego elige esa carpeta en Studio | Cabeceras, `cdal.lib`, documentación y herramientas para crear mods |
| `CDAL-Studio-<version>-setup.exe` | Ejecútalo y deja su carpeta | La aplicación Studio |

El SDK nunca va en la carpeta del juego: su `lib\cdal.dll` sería un segundo `cdal.dll`, y su carpeta `bsx` se mezcla con la carpeta `BSX` del juego. Si ya ha pasado, mira [El SDK descomprimido en el juego](#el-sdk-descomprimido-en-el-juego).

El zip del SDK de la misma versión trae la línea de comandos de Studio, `tools\cdal-studio.exe` ([La línea de comandos](#la-línea-de-comandos)). No es la aplicación: no tiene ventana, y al hacer doble clic abre la aplicación instalada o, si no la hay, dice dónde conseguirla. `tools\README.txt` en el SDK explica qué es cada herramienta.

Para compilar Studio tú mismo en Windows 10 u 11:

1. Instala [Rust](https://rustup.rs) y [Node.js 22](https://nodejs.org). El `rust-toolchain.toml` del repositorio elige la versión de Rust.
2. Instala los [requisitos previos de Tauri](https://v2.tauri.app/start/prerequisites/): las herramientas de compilación de C++ de Visual Studio 2022. WebView2 ya forma parte de Windows 10 y 11.
3. En un terminal, ve a la carpeta `studio/app` del repositorio y ejecuta:
   ```
   npm ci
   npm run tauri build
   ```
4. Los instaladores están en `target/release/bundle/`, en la raíz del repositorio (`nsis/` para el `.exe` de instalación, `msi/` para el `.msi`). La aplicación sola es `target/release/cdal-studio-app.exe`.

Mientras trabajas en el propio Studio, `npm run tauri dev` lo inicia con recarga en vivo.

En un PC de mantenedor con el Command Center, la tarea **CDAL app update** recompila e instala Studio después de cada merge a `main` que lo cambie.

## Vista de jugador

Un Studio recién instalado se abre aquí. Si ya trabajaste en un mod con Studio, se abre en las herramientas para autores. **Herramientas para autores de mods** y **Vista de jugador**, en la barra lateral, cambian de una a otra, y Studio recuerda tu elección.

- **Inicio** encuentra el juego a través de Steam y muestra lo único que hay que hacer: **Instalar CDAL**, **Actualizar** o nada. Si el juego no tiene cargador ASI, añade el Ultimate ASI Loader oficial; el que ya tengas no se cambia nunca. Si CDAL aún no está listo para tu versión del juego, lo dice en rojo.
- **Tus mods en CDAL** muestra tus mods que usan CDAL, con el resultado de la [web de estado de los mods](https://cdal-dev.github.io/status/mods.html). **Funciona** significa que CDAL tiene las direcciones que el mod necesita, no que el mod se haya probado en el juego.
- **Más** contiene las versiones, las actualizaciones automáticas de direcciones, el interruptor de BSX Overlay, **Reparar** y **Desinstalar**. Puedes quitar solo BSX y Lua, o también CDAL. Los demás mods y el cargador ASI se quedan.
- **Diagnóstico** muestra qué pasó cuando jugaste: cierres por error, congelaciones, los mods que se ejecutaron y las funciones desactivadas. **Copiar informe** lo copia para Discord.

Cierra el juego antes de instalar, actualizar o desinstalar.

## Modo básico y avanzado

Las herramientas para autores se abren en **modo básico**. Muestra solo lo que la mayoría de los autores necesita:

1. **Inicio** tiene tres opciones:
   - **Portarlo con mi agente de IA.** Elige la carpeta con el código de tu mod. Studio lo lee, empareja cada dirección con CDAL y, al pulsar **Portar**, inicia tu agente de IA en una copia del mod ([Siguiente: portarlo](#siguiente-portarlo)).
   - **Pedir al mantenedor de CDAL que lo porte.** Abre el formulario **Port my mod** en GitHub ([We can port it for you](../MOD_AUTHORS.md#we-can-port-it-for-you)).
   - **Inscribir mi mod.** Para un mod que ya usa CDAL: elige su carpeta y Studio abre **Inscribir** ([5. Publicar](#5-publicar)).

   Debajo, enlaces más pequeños sirven para portar sin IA, empezar un mod nuevo o leer un `.asi` compilado. Un problema en tu PC, como que no haya CDAL en el juego, aparece arriba en Inicio con **Muéstramelo**, que abre Configuración. Una línea debajo dice qué pasa después de una actualización del juego, con un enlace a [GAME_UPDATES.md](GAME_UPDATES.md) (en español). Pasa el ratón por encima de una opción para ver más detalles.
2. **Portar** es Mapa sin los detalles: cuántas de las direcciones del juego que usa tu mod están en CDAL, cada dirección que ha **desaparecido del juego** o que **aún no está en CDAL**, con su archivo y su línea, **Buscar y pedir ID** para las que aún no están en CDAL, y **Siguiente: portarlo**.
3. **Comprobar** muestra solo las líneas que necesitan tu atención; las que pasan se pliegan en una sola línea con **Mostrarlos**. Debajo, **Compilar** y **Ponerlo en el juego** compilan el port y lo copian en `bin64` ([Compilarlo y ponerlo en el juego](#compilarlo-y-ponerlo-en-el-juego)).
4. **Inscribir** lee las funciones de las llamadas a `require()` de tu código, con el nombre de cualquier `cdal::Feature` (o del plan de Portar antes de portar), muestra el estado en tu build del juego y ofrece **Copiar el código de inscripción y abrir Discord**: el código de una línea va a tu portapapeles para #mod-status. **usa el formulario de GitHub** es la otra vía ([ENROLL.md](ENROLL.md), en español). El ID de usuario de Discord, opcional, está en **Más opciones**; pasa el ratón por encima para ver cómo encontrar el tuyo.
5. **Editor Lua** (en Herramientas) abre el editor de BSX Lua, Visual Flow y el editor de paquetes de ajustes también en modo básico. Los hooks generados requieren la aprobación de Changes. Si un hook no está disponible, consulta el registro del script. Vuelve a compilar los flujos existentes para incluir esta comprobación.
6. **Última ejecución** (en Herramientas) inspecciona localmente desde `bin64` la última sesión de CDAL o sesiones archivadas, notas de fallo o bloqueo, funciones desactivadas, ASI duplicados, hooks externos y registros también en modo básico.

El **modo avanzado** muestra todo lo de abajo: los cinco pasos, el explorador de ID, el registro en directo, el Inspector, los recuentos del análisis, las tarjetas de funciones con **Añadir ID**, el plan, el C++ por función, el informe del análisis, **Guardar el plan en la carpeta del mod**, el JSON de inscripción y el estado en cada build del juego. Actívalo con **Modo avanzado** al pie de la barra lateral o en Ajustes; Studio recuerda la elección. Ambos modos analizan igual.

## Los cinco pasos (modo avanzado)

El lado izquierdo de la ventana enumera cinco pasos. Un punto muestra el estado de cada uno: rojo significa que algo hay que arreglar, verde que está hecho. Puedes volver a cualquier paso en cualquier momento.

### 1. Configuración

Studio comprueba tu ordenador sin preguntarte nada:

- **El juego.** Encuentra `CrimsonDesert.exe` a través de Steam y nombra el build del juego a partir del propio archivo, por ejemplo `1.0.0.3576`, y la carpeta que leyó. Ese es el build que tienes en el disco: mientras Steam no haya instalado una actualización del juego, es el anterior, y Studio nombra el build más nuevo que conoce. Un build que salió después de crear tu Studio se nombra a partir de los datos de CDAL del juego, que `Update CDAL.cmd` mantiene al día. Cuando Steam tiene el juego en más de una carpeta, Studio lee la primera y las enumera todas; elige el `bin64` desde el que juegas.
- **CDAL.** Comprueba que `cdal.dll` está instalado y que los datos de `CDAL/` cubren exactamente este build del juego. Compara la versión de `cdal.dll` con la versión de CDAL con la que se creó Studio: una más antigua recibe un aviso y los pasos para actualizarla (ejecuta `Update CDAL.cmd` en `bin64\CDAL` y responde `Y`, o descomprime a mano el `CDAL-<version>.zip` más reciente en `bin64`, que es lo que necesita el `Update CDAL.cmd` de la 0.7.0 o anterior), y una más nueva se anota.
- **El cargador de ASI y BSX.** Si están instalados. Studio reconoce el cargador por el nombre que lleva dentro del archivo e indica el ajuste que le impide cargar los mods de `bin64` (BSX importa para plugins de BSX y scripts de Lua; avisa si BSX no tiene plugins o el build del juego carece de hooks BSX verificados). **Ajustes de BSX** en esta página permite activar opciones INI de `[BSX]` / `[Lua]` / `[Overlay]` (incluidos `Delay` 0-3600s, `Gamepad` y `UncheckedBuild`, con descripciones emergentes; la mayoría requiere reiniciar el juego).
- **El SDK de CDAL.** El `CDAL-SDK-<version>.zip` descomprimido. Los proyectos nuevos de C++ y BSX lo necesitan, por las cabeceras y `cdal.lib`. Studio lee su versión y avisa cuando es más antigua que el CDAL que conoce Studio, o más nueva que el `cdal.dll` de tu juego (entonces compilarías con funciones que no puedes probar).
- **Qué está dónde.** Un aviso cuando hay archivos del SDK en `bin64`, cuando la carpeta del SDK que elegiste está dentro de la carpeta del juego, o cuando el propio Studio está instalado ahí. Inicio también los muestra, con **Muéstramelo**.
- **Lista de ID de Studio.** Studio lleva la lista de ID de CDAL del momento en que se compiló, y obtiene por sí solo la más reciente de las versiones de datos de CDAL en GitHub, una vez al día (**Ajustes > Catálogo de ID > Actualizar desde GitHub** lo hace ahora mismo; si GitHub limita las peticiones anónimas, Studio dice por qué y puedes iniciar sesión con la [GitHub CLI](https://cli.github.com)). Cuando tus datos de CDAL cubren un build del juego que la lista no conoce, Studio lo dice. Elegir el SDK más reciente también sirve: Studio usa por sí solo la lista más nueva del SDK, sin reiniciar.
- **Python y la CLI de GitHub.** Opcionales. Solo las herramientas de solicitud y de paquetes de direcciones necesitan Python.

Una comprobación fallida nombra el problema y tiene un botón que lo arregla o enseña cómo: elegir la carpeta del juego, abrir la página de versiones de CDAL, elegir la carpeta del SDK. Si Steam no conoce el juego (una copia fuera de Steam), elige a mano su carpeta `bin64`.

¿Arreglaste algo fuera de Studio, como descomprimir CDAL en `bin64`? Vuelve a la ventana de Studio: comprueba de nuevo por sí solo.

Debajo de las comprobaciones, **mods .asi en bin64** enumera cada mod instalado en el juego. Los mods que ya pasan por CDAL están en verde. Haz clic en cualquier mod para ver qué usa ([¿Solo tienes el .asi?](#solo-tienes-el-asi)).

### 2. Empezar

Hay dos opciones:

- **Portar mi mod existente.** Elige la carpeta con el código del mod (C, C++, Rust, C# o Lua), o arrastra la carpeta a la ventana de Studio desde cualquier paso. Studio recuerda las carpetas recientes y vuelve a abrir la última al iniciarse.
  - Una descarga de GitHub o Nexus Mods suele descomprimirse en una carpeta que solo contiene otra carpeta (`My-Mod@1a2b3c4\My-Mod\src\...`). Studio abre la carpeta interior, así que las rutas quedan como `src\...`.
  - Studio nombra el mod a partir de la carpeta: `Owner__My-Mod@1a2b3c4` y `My-Mod-main` pasan a ser `My-Mod`. Cambia el nombre en Mapa.
  - Una carpeta reciente que se movió o se borró se quita de la lista, con un mensaje.
- **¿Solo tienes el .asi?** Mira [abajo](#solo-tienes-el-asi).
- **Crear un mod nuevo.** Elige un tipo, escribe su nombre y pulsa **Crear proyecto**:
  - **Mod de C++ (.asi):** proyecto de CMake con la comprobación del proceso, un hilo de trabajo, `cdal::init()`, un `require()` por función y un hook cuyo propietario es tu mod. Enlaza `cdal.lib` y no incluye `cdal.dll`.
  - **Plugin de BSX (C):** un plugin de BSX que enumera sus ID, para que BSX los compruebe antes de cargarlo (también ofrece una plantilla **HUD** con `BSX.Overlay.UI/1` y `BSX.World/1`).
  - **Script de BSX Lua:** un `script.json`, `main.lua` y `settings.ini` (plantilla `basic`, `panel`, `gameplay`, `tweak_pack` o `visual_flow`). No necesita compilador.

  Cada proyecto trae también un README y un AGENTS.md para tu agente de IA. Studio no escribe en una carpeta que ya tenga archivos.

#### ¿Solo tienes el .asi?

Un mod compilado no se puede portar: el port cambia el código fuente, y un `.asi` no lo tiene. Pero Studio puede decirte qué usa el mod y llevarte al código. Pulsa **¿Solo tienes el .asi?** en Empezar, suelta el `.asi` en la ventana o haz clic en un mod en Configuración. Studio lee el archivo (nunca lo ejecuta) y muestra:

- **Si ya usa CDAL** (carga `cdal.dll`). Entonces no hay nada que portar.
- **Sus patrones de bytes.** Muchos mods guardan como texto, o como bytes con una máscara, dentro del `.asi` los patrones con los que buscan en el juego. Studio enumera cada uno con los ID de CDAL que coinciden y su estado en el build actual del juego. Un patrón cuyos ID no tienen dirección en el build actual probablemente también falla en el mod, así que esa función seguramente está rota en esta versión del juego.
- **Su biblioteca de hooks** (MinHook, SafetyHook, Detours...), si comprueba que el proceso es `CrimsonDesert.exe`, y las DLL que carga.
- **Dónde puede estar su código.** Enlaces de GitHub y Nexus Mods escritos dentro del archivo. Con un enlace de GitHub, **Conseguir el código y portarlo** descarga el código en `Documents\CDAL Studio\sources` y lo abre en Mapa. Una segunda pulsación abre la copia que ya está allí.

¿No hay enlace? La página de Nexus Mods del mod suele enlazar su código; si no, pregunta al autor. Sin el código, la [herramienta de solicitud de ID](../REQUEST_IDS.md) registra las direcciones del juego que usa el mod ejecutándolo en el juego. Portar el mod de otra persona está bien para tu propio uso; publicar el port necesita el permiso del autor original.

### 3. Mapa (solo al portar)

Studio ejecuta el análisis de port sobre tu código, igual que `python -m cdal_tools port-scan`, y tarda una fracción de segundo. Las líneas que son solo un comentario (`//`, una línea de comentario de bloque, `;` o `--`) no cuentan, así que un patrón de ejemplo o una llamada de hook que comentaste no aparecen; las líneas `#define` sí. Después muestra:

- **Cada patrón de bytes** de tu código, con los ID de CDAL que tienen los mismos bytes y su estado en cada build del juego.
- **Direcciones fijas en el código** que coinciden con una dirección de CDAL.
- **Llamadas de hook y de parche** a través de MinHook, SafetyHook, Detours o `VirtualProtect`, cada una con la receta de CDAL que la sustituye.
- **Las comprobaciones de arranque**: si `DllMain` comprueba el proceso e inicia un hilo.
- **Otros programas**: un `.asi` o una DLL que el mod lleva o carga, y las comprobaciones del hash o la versión del archivo del juego. Para cada programa, **Tu mod tiene más de una parte** pregunta por su código fuente: **Elegir carpeta…** lo añade a la copia en `parts/`, para que el agente porte los dos en el mismo trabajo; **No lo tengo** lo apunta como no portado ([PORTING.md, receta 12](../../agents/PORTING.md#recipe-12-a-mod-that-carries-or-loads-another-program)).

Studio agrupa los hallazgos en **funciones**. Enlaza cada llamada de hook con el patrón del que saca su dirección (un patrón en la misma función, en una función a la que llama, como `target = ScanForX(); SafetyHookMid::create(target, ...)`, o un patrón guardado como constante con nombre o `#define` que usa la función del hook, como `static const char* kApply = "48 8B ...";` en una cabecera y `FindPattern(kApply)` en el hook), y pone el patrón en la función del hook; todo lo demás se agrupa por archivo de código. El enlace es una coincidencia de texto, así que compruébalo. Puedes renombrar las funciones, mover ID entre ellas o añadir un ID con el autocompletado (Intro añade la primera coincidencia). Cada función se convierte en un `require({...})` del plan. Tus tarjetas se quedan como las dejaste mientras visitas otros pasos; **Analizar de nuevo** pregunta antes de empezarlas de cero.

**Incluir bibliotecas incluidas** también lee carpetas como `minhook/`, `safetyhook/` y `third_party/`. Déjalo desactivado salvo que tu propio código esté ahí.

Las pestañas de salida muestran:

- **Plan:** la tabla de funciones y los pasos, como en PORTING.md.
- **C++:** para cada función, la llamada a `require()` y un `FunctionHook`, `MidHook` o lectura de datos por cada ID, con tu mod como propietario.
- **Para tu agente de IA:** un prompt para cualquier agente de IA de programación. Nombra la carpeta del SDK de CDAL que elegiste y le pide al agente que siga AGENTS.md y el plan.
- **Informe del análisis:** el informe completo del análisis de port.

**Guardar el plan en la carpeta del mod** escribe allí `cdal-port-plan.md`, `cdal-port-features.cpp`, `cdal-port-ids.md` (qué es cada ID), `cdal-agent-prompt.txt` y `cdal-port-scan.md`. No cambia nada más. El análisis de port (aquí y en `port-scan`) y Comprobar se saltan los archivos cuyo nombre empieza por `cdal-port-` o `cdal-agent-`, porque nombran patrones sin ser código del mod.

Un patrón escrito como varias cadenas literales en líneas seguidas (`"48 8B 05 "` y luego `"?? ?? ?? ??"`) se lee como un solo patrón, igual que el compilador las une. Cuando los bytes de un patrón coinciden a la vez con un ID de código retirado y con un offset de estructura actual leído de la misma instrucción, Studio trata el código como desaparecido (el offset no puede hacer de sitio de hook).

Los patrones sin ID de CDAL aparecen en dos recuadros:

- **Desaparecidos del juego:** los bytes coinciden con un ID retirado. El juego actual ya no tiene ese código, así que esta parte del mod ya no funciona, portada o no. No portes el patrón: pasa la parte a lo que nombre la descripción del ID retirado. Después de **Siguiente: portarlo**, Comprobar enumera cada uno con su arreglo (abajo).
- **Aún no está en CDAL:** el juego sigue teniendo el código, pero CDAL no tiene ID. Pide un ID para una dirección que otros mods también podrían usar ([REQUEST_IDS.md](../REQUEST_IDS.md)): **Buscar y pedir ID** inicia la herramienta de solicitud del SDK (`tools\request-ids.ps1`) en una ventana de PowerShell, donde hace sus preguntas, registra en el juego cada dirección que usa tu mod instalado y rellena la solicitud. Necesita la carpeta del SDK (Configuración o Ajustes) y Python. Pon una dirección que solo necesita tu mod en tu paquete de direcciones ([PACKS.md](../PACKS.md)).

#### Siguiente: portarlo

El recuadro bajo los recuentos ofrece tres vías. **Preguntar al mantenedor** abre el formulario **Port my mod** con el nombre de tu mod ya puesto. Las otras dos hacen una copia de tu mod a su lado, `<folder>-cdal` (o `-cdal-2` y así), sin las carpetas de salida de compilación, y trabajan ahí: tu propia carpeta nunca cambia. Studio abre entonces la copia, así que Mapa y Comprobar la siguen. Elige antes la carpeta del SDK de CDAL (Configuración o Ajustes): el prompt la nombra y la compilación la necesita.

**Con un agente de IA.** Studio pone en la copia el plan, el C++ por función, el prompt y el informe del análisis, y luego inicia ahí el agente. Muestra un botón por cada agente que encuentra en tu PC:

- **Claude Code** y **Codex CLI** se inician en una ventana nueva titulada **CDAL port**, en la copia, ya con la petición de leer el archivo del prompt y portar el mod.
- **Cursor** y **VS Code** abren la copia con el prompt en tu portapapeles: pégalo en su chat de IA en modo agente.
- **Otra IA** hace la copia y copia el prompt, para cualquier otra herramienta que pueda editar archivos.

La parte de Studio termina cuando el agente se ha iniciado. El port ocurre en la ventana del agente y puede tardar: responde allí a sus preguntas (busca **CDAL port** en la barra de tareas si se abrió detrás de Studio). Studio pasa a Comprobar, que solo observa: comprueba de nuevo la copia cada vez que el agente guarda un archivo. El agente termina escribiendo `cdal-port-handover.md`, que Comprobar lee (más abajo). Cuando el agente termine, compila y prueba el resultado.

![La pestaña Sin agente, con lo que Studio prepara por ti](../img/porting/studio-port-without.png)

**Sin agente ① («Configurarlo por mí» ②).** Studio hace en la copia las partes que tienen una sola respuesta correcta:

1. Añade `cdal_port.cpp` y `cdal_port.hpp` junto a `DllMain`: la comprobación del proceso, `cdal::init()` la primera vez que una función lo pide (desde el propio hilo de tu mod, nunca desde `DllMain`), `cdal_port::require(feature, {ids})`, que registra por qué una función está desactivada, `cdal_port::owner()` para las opciones de hook, y un archivo `<mod>.cdal.log` junto al mod.
2. Pone `if (reason == DLL_PROCESS_ATTACH && !cdal_port::in_game_process()) return TRUE;` como primera línea de `DllMain`.
3. Añade CDAL a la compilación: `cdal_port.cpp`, `CDAL_SHARED`, la carpeta `include` del SDK y `cdal.lib`, en el primer `CMakeLists.txt` que compila una DLL y en cada proyecto de Visual Studio que lo hace. Cualquier otro sistema de compilación recibe una tarea pendiente.

No cambia nada más, así que la copia sigue compilando y funcionando como tu mod. Lo que queda está en **Comprobar**, en **Falta por portar**: un elemento por hook, con el archivo y la línea, el patrón que usa, el ID de CDAL que lo sustituye y el código que pegar en lugar de la llamada antigua. El código nombra tu propio detour y la variable que guardaba el original, también cuando la llamada antigua está dentro de un `if` o los pasa a través de conversiones como `(void*)&MyDetour`. Una llamada de preparación como `MH_Initialize` es un elemento aparte: bórrala cuando hayas movido los hooks. Los elementos que esperan un ID de CDAL se enumeran aparte de los tuyos. El último elemento, quitar la antigua biblioteca de hooks de la compilación, se marca solo cuando no queda ninguna llamada de hook y Comprobar no encuentra MinHook, SafetyHook ni Detours en los archivos de compilación.

El nombre de función en cada `cdal_port::require("Feature", {...})` es lo que Comprobar cuenta como una función y lo que **Inscribir** muestra a los jugadores, así que dale a cada una su propio nombre (el código que da Studio empieza con el nombre de función del plan). [Pasar tu mod .asi a CDAL](PORTING_GUIDE.md#forma-a-con-cdal-studio) (en español) lo explica paso a paso con capturas.

![Desaparecidos del juego: el hook antiguo, la nota de CDAL y el código de su sustituto](../img/porting/studio-check-gone.png)

Cada parte que usa código que el juego ya no tiene recibe un elemento en **Desaparecidos del juego** ①, con la nota de CDAL sobre el ID retirado ② (por qué desapareció, qué usar ahora) y uno de dos arreglos:

- **Usar el sustituto.** Cuando la nota nombra ID actuales, el elemento los nombra y da el código ③: un hook en el primero que se pueda enganchar (un mid hook cuando es una instrucción dentro de una función) o, cuando la nota dice que hay que leer una global o un offset de estructura, un `require()` con las lecturas. El sustituto es otro sitio del juego, así que lee su descripción y reescribe el callback para sus registros y argumentos.
- **Hay que volver a mapearlo.** Cuando ningún ID actual cubre todavía el código, **Pedir un sitio nuevo** ④ abre en GitHub el formulario **Request an ID** de CDAL ya rellenado: lo que hacía el código antiguo, los patrones antiguos del mod y el nombre del mod. Añade allí lo que hace tu mod y envíalo. Los mantenedores buscan el sitio con el mismo efecto en el juego actual y añaden un ID; con los siguientes datos de CDAL, Comprobar muestra el elemento con ese ID y su código. Hasta entonces, deja la función desactivada con `require()` para que el resto del mod funcione. Un elemento se marca solo cuando un análisis nuevo ya no encuentra su llamada ni sus patrones antiguos. El código supone que la función de instalación devuelve `false` para «desactivada»; cámbialo a como lo diga tu función, y lee antes la descripción del ID (registros, offset).

### 4. Comprobar

Studio comprueba la lista «Done means» de AGENTS.md contra tu código cuando abres este paso, y de nuevo por sí solo cada vez que guardas un archivo en la carpeta del mod. Deja el paso abierto junto a tu editor mientras portas y mira cómo las líneas rojas se vuelven verdes. **Comprobar de nuevo** lo ejecuta a mano. La lista:

- `DllMain` solo comprueba el proceso e inicia un hilo. Studio lee su cuerpo de la compilación CDAL y las funciones a las que llama, y nombra cada llamada que no debe estar ahí.
- El hilo llama a `cdal::init()` y registra `cdal::last_error()`.
- Cada función tiene un `require()` con todos sus ID.
- Ningún ID retirado. Se marcan los ID sin valor en tu build del juego.
- No queda ninguna dirección del juego, RVA ni patrón de bytes.
- Cada hook y parche del juego pasa por `cdal::hooks` (los hooks de Win32 y DirectX pueden quedarse), y no queda MinHook, SafetyHook ni Detours en la compilación.
- La compilación define `CDAL_SHARED`, enlaza `cdal.lib` y no incluye `cdal.dll`.
- No queda ningún otro programa sin portar (los recursos de datos `.rc` no PE verificados y las cargas de DLL de Windows o gráficos no cuentan), ni ninguna comprobación del hash o la versión del archivo del juego.

Arriba, Comprobar muestra **Portado por completo** o **Portado en parte** con lo que falta (ID que esperan un valor con **Pedirla**, programas sin portar, trabajo del paquete de direcciones, funciones desactivadas) y notas no bloqueantes del agente en `cdal-port-handover.md`. Las líneas rojas prevalecen sobre una entrega marcada como «totalmente portada».

Las líneas rojas hay que arreglarlas antes de publicar. Las amarillas merecen un vistazo. Cada línea nombra el archivo y la línea donde lo encontró. El paso también calcula la línea **«Requires CDAL x.y»** (p. ej., `0.8` para `func_start` / `find_in_func`, `0.9` para `find_ptr`, `0.9.2` para `read store32`) para la página de tu mod a partir de las funciones que usas, y la compara con el `cdal.dll` de tu juego: si el tuyo es más antiguo, lo dice antes de que pruebes. **Copiar como lista de comprobación** da la lista en Markdown.

Los scripts de Lua comprueban `script.json`, los paquetes sincronizados `uses`/`needs_ids` (incluido `"photo"`), los catálogos `locales/*.json`, las llamadas `game.photo.*` y los ID ausentes o retirados. Studio indica que los scripts que usan `game.focused_player()` o `character_changed` requieren `[Lua] SnapshotProvider=1`.

#### Compilarlo y ponerlo en el juego

Debajo de las comprobaciones, **Compilarlo y ponerlo en el juego** hace los dos pasos que siguen a un port:

1. **Compilar** compila el mod (Release, x64). Un `CMakeLists.txt` en la raíz del mod se compila con el CMake que instala Visual Studio (o uno en el `PATH`) en `build\cdal-studio`, dentro de la carpeta del mod; si no, el primer `.sln` (o `.vcxproj`) se compila con MSBuild. Necesita Visual Studio 2022 o sus Build Tools con «Desktop development with C++» (y «C++ CMake tools for Windows» para CMake). Studio muestra el archivo que compiló, o cada error con su archivo y su línea; **Mostrar la salida de compilación** tiene el resto.
2. **Ponerlo en el juego** copia mods `.asi` en `bin64\<name>.asi` o plugins BSX (que exporten `bsx_plugin_query`) en `bin64\BSX\plugins\<name>.dll`, haciendo copia de seguridad si ya existe el archivo. Cierra el juego antes; quita tú mismo versiones antiguas con otro nombre de archivo.
3. **Abrir el registro en directo** sigue `CDAL\hooks.log` mientras pruebas.

Un mod que se compila de otra forma (un script, otro compilador) recibe un error que lo dice: compílalo como siempre.

### 5. Publicar

1. **El archivo de inscripción**, rellenado a partir de tu código como en `cdal enroll --source` (a partir del plan de Mapa mientras el código aún no tiene `require()`). Revisa los nombres, marca las funciones **Principal** y añade tu página de Nexus Mods; [ENROLL.md](ENROLL.md) (en español) explica qué te da inscribir el mod.
2. **Estado en cada build del juego.** «Sigue funcionando», «algunas funciones desactivadas» o «roto», calculado igual que en el [tablero de estado de mods](ENROLL.md#qué-significa-el-estado) (en español).
3. **Envíalo**: **Copiar código de inscripción** para Discord, usa **Enroll a mod**, o guarda `<key>.json`. Los errores en el archivo (como caracteres prohibidos) bloquean el guardado hasta corregirse. Un mod portado en parte requiere primero marcar la casilla de confirmación, con texto listo para la página del mod siempre que haya funciones desactivadas.
4. **Pruébalo en el juego** (solo en modo avanzado). Los pasos, con un botón al registro en directo.
5. **Después de una actualización del juego** (solo en modo avanzado). Lo que haces tú y lo que hacen tus jugadores: tú nada, los jugadores `Update CDAL.cmd` ([GAME_UPDATES.md](GAME_UPDATES.md), en español).

## Herramientas

- **Explorador de ID.** Busca cualquier ID de CDAL por nombre, por palabras de su descripción o por número: «apply stat delta» encuentra primero `StatusComponent::ApplyStatDelta`. Filtra por tipo, por área o por «tiene valor en mi build del juego». Cada ID muestra qué es, los registros o argumentos, su prototipo comprobado, su dirección y su estado en cada build, y sus firmas. Los botones de copiar dan el nombre de C++, el nombre de C, la entrada de `script.json` o el nombre corto `ids::`.
- **Registro en directo.** Sigue `CDAL\hooks.log` mientras juegas: cada hook y parche, su propietario y su cadena, los rechazos con su motivo, y los mods que engancharon el mismo sitio sin CDAL. **Qué salió mal** explica cada rechazo con palabras sencillas, por ejemplo un conflicto con el parche de otro mod o un ID sin dirección en este build, y enlaza al ID en el explorador de ID. Pasa el ratón por una línea para ver la misma explicación. **Solo mi mod** y **Solo problemas** filtran la lista. Cuando tu mod escribe su propio registro junto al juego, Studio también lo muestra.
  - Solo lee las líneas añadidas desde la última vez, así que una sesión larga no cuesta nada. Un registro de más de 2 MB se abre por sus últimos 2 MB.
  - Cuando el juego se inicia de nuevo, el registro empieza de cero: Studio lo nota, vacía la lista y cuenta el reinicio.
  - La lista sigue las líneas nuevas mientras estás al final. Desplázate hacia arriba para leer, e **Ir a las líneas más recientes** te devuelve abajo.
- **Editor Lua.** En los scripts escritos a mano, Studio comprueba las [habilidades de la API 10](../BSX_ABILITIES.md) y las aprobaciones necesarias. Crea mods desde **Plantillas iniciales** (**Paquete de ajustes (sin código)**, **Visual Flow**, Lua), **Ejemplos funcionales** (entre ellos [Crimson Frame](../../../bsx/lua/cookbook/crimson_frame/README.md)), **Funciones personalizadas** (paquetes modulares + **Helper Kit**) o **AI Assist**, edita `BSX/scripts/` en CodeMirror 6 (`Ctrl+S` guarda en todos los modos, resaltado, autocompletado, hover, diagnósticos), explora **API completa** (**En juego**, **Vista previa**, **Problema conocido**, incluidos `bsx.i18n`/eventos de interacción), **Recetas** y **Guía**, usa `tweaks.json` v6 (**Ajustes** + **Vista previa en vivo**) o `flow.json` (**Visual Flow**, lienzo HUD 2D, acciones de cámara/HUD/sangre/física, selectores en vivo -> `main.lua`, API 9; no sobrescribe un `main.lua` escrito a mano), gestiona scripts (**Importar .zip**, **Activar**/**Desactivar**, **Aprobar**/**Revocar**, **Iniciar juego**), **Recarga en vivo**, **Consola del juego** (`[Lua] DevMode=1`), **VS Code**, pruebas sin conexión (`bsx-lua-run --mock-world`) y **Exportar .zip** (`bin64/BSX/scripts/…`, `INSTALL.txt`, texto para Nexus).
- **Inspector.** Con `[Lua] DevMode=1` activo (activable aquí en 1 clic; `[Lua] SnapshotProvider=1` viene activo por defecto, y disponible en solo lectura por MCP `inspect_game` / `search_items`), consulta el estado del jugador y mundo, **Estado de UI** (`world_map_open`, `main_menu_open`, `menu_open`), coordenadas XYZ, actores cercanos (`SnapshotProvider=1`), el **Monitor de eventos** en vivo, búsquedas paginadas en todas las **Tablas** en vivo (`items`, `recipes`, **Audio Wwise**, **Audio observado**, etc., `-> Ajuste` / `-> Flow`), prioridades compartidas de `game.hooks` (`BSX/lua_overrides.ini`) y solapamientos de `.asi` C++ (`CDAL/hooks.log`).
- **Última ejecución.** Lee `CDAL\session.json`, los archivos conservados en `CDAL\runs\*`, notas de fallo, bloqueo o salida (con líneas `Signature:` copiables y listas de sospechosos), funciones desactivadas (con etiquetas `error_code`), módulos con hooks, ASI duplicados, hooks externos, binarios archivados y finales de `hooks.log` / `bsx.log` desde `bin64`, y copia un resumen en texto plano.
- **Ajustes.** Modo avanzado, idioma ([TRANSLATING.md](../../maintainers/TRANSLATING.md)), carpetas del juego y SDK, tu nombre, catálogo de ID, tema, **Tamaño** (`75%–125%`), **Tamaño de fuente**, **Copiar config. MCP** y registro de Studio.

### Teclado

| Teclas | Va a |
|---|---|
| Ctrl+1 a Ctrl+5 | Los cinco pasos (Ctrl+1 a Ctrl+3 en modo básico: Portar, Comprobar, Inscribir) |
| Ctrl+K | Explorador de ID, con el cuadro de búsqueda listo (modo avanzado) |
| Ctrl+L | Registro en directo (modo avanzado) |
| `Ctrl+-` / `Ctrl+=` / `Ctrl+0` | Alejar, acercar o restablecer el tamaño de la interfaz |

Studio recuerda el tamaño y la posición de la ventana.

## Cuando algo sale mal

Studio dice qué falló y qué hacer después, en la pantalla donde ocurrió. Detrás de eso:

- **Se abre una ventana negra y se cierra enseguida.** Iniciaste `tools\cdal-studio.exe` del SDK. Esa es la [línea de comandos](#la-línea-de-comandos) de Studio, no la aplicación. Instala la aplicación con `CDAL-Studio-<version>-setup.exe` ([Instalar](#instalar)) e inicia **CDAL Studio** desde el menú Inicio. Desde la 0.7.5, hacer doble clic en `cdal-studio.exe` abre la aplicación instalada, o explica esto y espera a que pulses Intro.
- **El registro de Studio.** Studio escribe todo lo que hace, y cada error con su motivo, en `studio.log`. En Windows está en `%LOCALAPPDATA%\dev.cdal.studio\logs\`. **Ajustes > Registro de Studio** muestra el final y tiene **Abrir carpeta**. Si el propio Studio se cuelga, el registro tiene una línea `PANIC` que dice dónde.
- **Avisar de un fallo.** **Ajustes > Crear un informe de fallo** y luego **Copiar informe**. El informe tiene la versión de Studio, el build del juego, el catálogo, las comprobaciones de Configuración y el final del registro de Studio, con tu carpeta de usuario sustituida por `%USERPROFILE%`. Pégalo en un issue de GitHub o en el servidor de Discord.
- **«Contiene más de 60000 archivos y carpetas».** Elegiste una unidad o toda tu carpeta de usuario. Elige la carpeta con el propio código del mod.
- **No se encontraron patrones.** El análisis no encontró patrones de bytes, direcciones ni hooks. Comprueba que elegiste la carpeta del código, no la carpeta con el `.asi` compilado. Si solo tienes el `.asi`, la [herramienta de solicitud de ID](../REQUEST_IDS.md) encuentra las direcciones que usa ejecutándolo en el juego.
- **«Studio encontró un fallo aquí».** Algo falló dentro de Studio. La ventana sigue funcionando; los detalles están en el registro de Studio. Crea un informe de fallo (arriba) y envíalo.
- **«Los ajustes de Studio estaban dañados».** Studio no pudo leer `settings.json`, lo guardó como `settings.json.bad` y empezó con los valores por defecto. Vuelve a elegir las carpetas del juego y del SDK en Configuración si no se encuentran.
- **Studio sigue pareciendo ocupado después de «Portarlo con mi agente de IA».** No lo está: el agente trabaja en su propia ventana **CDAL port** ([Siguiente: portarlo](#siguiente-portarlo)).
- **Studio muestra un build del juego más antiguo de lo que esperas.** Steam aún no ha instalado la actualización del juego: deja que termine y vuelve a Studio. Si Configuración nombra una carpeta desde la que no juegas, elige tu `bin64` con **Carpeta del juego…**.
- **Los estados parecen desfasados después de una actualización de CDAL.** Pulsa **Ajustes > Catálogo de ID > Actualizar desde GitHub** ([Lista de ID de Studio](#1-configuración)), o **Cargar desde una carpeta…** en el mismo sitio para un SDK nuevo o una copia del repositorio. Si un catálogo que cargaste así se mueve o se daña después, Studio lo dice al iniciarse y usa el suyo integrado.

Tus ajustes están en `%APPDATA%\dev.cdal.studio\settings.json`. Borra ese archivo para empezar de cero.

### El SDK descomprimido en el juego

Configuración avisa con **Archivos del SDK de CDAL en el juego** cuando `bin64` tiene el `include\cdal\cdal.hpp` o el `lib\cdal.dll` del SDK. Para arreglarlo:

1. Cierra el juego.
2. Descomprime de nuevo `CDAL-SDK-<version>.zip` en una carpeta propia, como `C:\CDAL-SDK`, y elígela en Studio (**Carpeta del SDK…** en Configuración, o en Ajustes).
3. Borra de `bin64` lo que solo tiene el SDK: las carpetas `include`, `lib`, `docs`, `python`, `db`, `tools` y `examples`, y los archivos `README.md`, `CHANGELOG.md`, `AGENTS.md`, `CLAUDE.md`, `CONTRIBUTING.md`, `llms.txt`, `LICENSE` y `THIRD_PARTY_NOTICES.md`. Conserva `cdal.dll` y la carpeta `CDAL`, y los archivos de licencia que hay dentro de `CDAL`.
4. Si usas BSX: la carpeta `bsx` del SDK fue a parar a la carpeta `BSX` del juego. Borra `bin64\BSX` y `bin64\BSX.asi` y vuelve a descomprimir `CDAL-BSX-<version>.zip` en `bin64`. Tus propios plugins y scripts de BSX están en `BSX\plugins` y `BSX\scripts`: cópialos fuera antes.
5. Studio instalado en el juego (**CDAL Studio en la carpeta del juego**): ejecuta `uninstall.exe` en esa carpeta, luego vuelve a ejecutar el instalador y deja su carpeta.

## La línea de comandos

`cdal-studio` ejecuta las mismas comprobaciones sin la ventana. El zip del SDK lo trae como `tools\cdal-studio.exe` (desde la 0.7.1). También puedes compilarlo con `cargo build --release -p cdal-studio-cli` desde la raíz del repositorio; queda en `target/release/cdal-studio.exe`.

Ejecútalo desde un terminal: en el Explorador de archivos, abre la carpeta `tools` del SDK, haz clic en la barra de direcciones, escribe `cmd` y pulsa Intro; luego escribe uno de los comandos de abajo. Hacer doble clic en `cdal-studio.exe` no ejecuta ningún comando: abre la aplicación Studio instalada, o explica dónde conseguirla y espera a que pulses Intro. Cuando lo inicias desde el Explorador con un comando (un acceso directo, o una carpeta soltada encima), espera a que pulses Intro al final para que puedas leer el resultado. Nunca espera cuando su entrada o su salida están redirigidas, así que los scripts y los agentes de IA no se quedan bloqueados.

```
cdal-studio doctor                         encuentra el juego y comprueba CDAL, sus datos, el cargador de ASI y BSX
cdal-studio status                         qué tiene instalado un jugador, qué hay nuevo y qué hacer a continuación
cdal-studio install --bsx --loader         instala o actualiza CDAL, BSX y un cargador de ASI (--bsx y --loader son opcionales)
cdal-studio uninstall --yes                quita CDAL y BSX; quedan los scripts, los ajustes, los demás mods y el cargador
cdal-studio uninstall --bsx-only --yes     quita solo BSX y Lua; CDAL se queda
cdal-studio ids apply stat delta           busca en los ID; un número de ID muestra ese ID completo
cdal-studio scan <mod source> -o scan.md   el análisis de port (el mismo informe que port-scan)
cdal-studio plan <mod source> --name "My Mod" --sdk <SDK folder> -o <folder>   (--part core.asi=<its source>)
cdal-studio setup <mod source> --name "My Mod" --sdk <SDK folder>   «Configurarlo por mí»: la copia, su preparación y lo que queda
cdal-studio todo <copy>                    lo que falta por portar en esa copia; sale con 1 mientras queden elementos abiertos
cdal-studio check <mod source>             las comprobaciones de «Done means», el veredicto y lo que queda; sale con 1 si una falla
cdal-studio build <mod source> --install   lo compila (Release, x64) y copia el .asi en el bin64 del juego
cdal-studio new cpp --name "My Mod" --sdk <SDK folder>
cdal-studio enroll [--source] <mod source> --name "My Mod" --author me -o my-mod.json   (--code, --pinned-addresses, --bsx-plugin, --public-ids)
cdal-studio inspect MyMod.asi              un mod compilado: sus patrones y sus ID, su biblioteca de hooks, enlaces a su código
cdal-studio fetch <GitHub link> --dir <folder>   descarga el código de un mod; imprime la carpeta que hay que portar
cdal-studio hooks --owner "My Mod"         lee CDAL\hooks.log, con qué hacer bajo cada rechazo
cdal-studio last-run [--game <bin64>] [--run <id>]   lee la última sesión de CDAL o una archivada, notas, funciones desactivadas y registros
cdal-studio bsx-config --set Lua.DevMode=1             lee o actualiza los interruptores INI de BSX, BSX Lua y Overlay
cdal-studio mcp [--game <bin64>] [--sdk <folder>] [--allow-deploy]   servidor stdio de Model Context Protocol
```

Añade `--json` a cualquier comando para obtener la salida en JSON, y `--catalog <folder>` para usar un `docs/reference/ids.json` más nuevo. El JSON de un ID también da `why_none` por build. `cdal-studio help` enumera todas las opciones.

## Para mantenedores

- El workspace de Rust está en la raíz del repositorio ([studio/README.md](../../../studio/README.md) enumera sus partes): `studio/core` (las comprobaciones, compartidas por la aplicación y la línea de comandos), `studio/cli` y `studio/app/src-tauri`. La interfaz es Svelte 5, en `studio/app/src`.
- `studio/core` incrusta `docs/reference/ids.json` al compilarse. Recompila Studio cuando `python -m cdal_tools gen` cambie el catálogo.
- El análisis de port copia `python/cdal_tools/port_scan.py`, y las reglas de inscripción copian `python/cdal_tools/mods.py`. Cuando cambie cualquiera de los dos archivos de Python, cambia también la copia en Rust y luego ejecuta `cargo test --workspace` y `python -m pytest python/tests/test_studio_parity.py` (compara los dos análisis sobre los ejemplos, y se salta si `cdal-studio` no está compilado).
- Antes de un pull request: `cargo test --workspace` y, en `studio/app`, `npm run check` y `npm run build`.
