<!-- translated from QUICKSTART.md#players @ d2f43f82 -->
# Inicio rápido: jugadores

> Esta página se tradujo automáticamente. La [versión en inglés](../QUICKSTART.md#players) es la referencia; avisa de un error en #help en el Discord de CDAL. Solo traduce la parte de los jugadores; la de los autores de plugins está [en inglés](../QUICKSTART.md#plugin-authors).

CDAL es una biblioteca de direcciones compartida para los mods de Crimson Desert. Cada sitio de `CrimsonDesert.exe` que necesitan los mods tiene un número permanente, su **ID**; un mod pide el ID y recibe la dirección para la versión del juego que se esté ejecutando.

## Antes de empezar

Necesitas:

1. **Ultimate ASI Loader** en la carpeta `bin64` del juego (su `winmm.dll`), el mismo cargador que piden la mayoría de los mods `.asi`. Un archivo `.asi` es un mod en forma de DLL que este cargador inicia con el juego.
2. **Un mod que use CDAL.** Por sí solo, CDAL no hace nada.

## Instalar CDAL

1. Descarga `CDAL-<version>.zip` de las [versiones](https://github.com/cdal-dev/CDAL/releases) (o desde Nexus Mods).
2. Descomprímelo en la carpeta que contiene `CrimsonDesert.exe`. En Steam es `steamapps/common/Crimson Desert/bin64`. Obtienes `cdal.dll` y una carpeta `CDAL/` junto al ejecutable.
3. Eso es todo. Los mods que usan CDAL lo encuentran solos, y los que no lo usan no se ven afectados.

Instala CDAL a mano, una vez para todos tus mods. Nunca instales un segundo `cdal.dll` del zip de un mod; tiene que haber uno solo por carpeta del juego.

Para comprobar que funciona, inicia el juego con un mod que haga hook a través de CDAL (un **hook** redirige una función del juego al código del mod). `bin64\CDAL\hooks.log` enumera cada hook colocado con CDAL, el mod al que pertenece y cualquier otro hook encontrado en la misma dirección.

Para quitar CDAL y BSX, cierra el juego, abre `bin64`, escribe `powershell` en la barra de direcciones, pulsa Intro y ejecuta `& '.\CDAL\Update CDAL.cmd' -UninstallCdal`. Los mods que los necesitan dejan entonces de cargarse. El cargador de ASI, los demás mods y tus scripts y ajustes de BSX se quedan; añade `-DeleteUserFiles` para borrar también esos scripts y ajustes. Para quitar solo BSX y conservar CDAL, usa `-UninstallBsx` en su lugar. [CDAL Studio](STUDIO.md#vista-de-jugador) hace ambas cosas con botones. No borres las carpetas a mano: otros mods pueden guardar archivos en ellas.

## Después de una actualización del juego

En resumen: ejecutas una herramienta, y los mods en CDAL no necesitan actualización. [Qué pasa cuando el juego se actualiza](GAME_UPDATES.md) explica lo que hacen los jugadores y lo que hacen los autores de mods.

Los mods que usan CDAL siguen funcionando, con como mucho alguna función suelta desactivada hasta que salgan las nuevas direcciones. Para conseguirlas:

1. Cierra el juego.
2. Haz doble clic en `Update CDAL.cmd` en `bin64\CDAL`. Si Windows dice «Windows protegió su PC», haz clic en **Más información** y luego en **Ejecutar de todas formas**.
3. Encuentra el juego, descarga los datos de CDAL para tu versión del juego (`CDAL-data-<build>.zip` de la página de [versiones](https://github.com/cdal-dev/CDAL/releases)), los comprueba y los pone en `bin64\CDAL`. No cambia nada más.
4. Si ha salido una versión más nueva de CDAL, pregunta `Install CDAL v<version> now?`. Escribe `Y` y pulsa Intro para instalarla, o solo Intro para saltarla.

Vuelve a ejecutarlo siempre que la página de un mod pida datos de CDAL más nuevos: el mismo zip se actualiza cuando los mods reciben ID nuevos.

### Instalar una versión más nueva de CDAL

`Update CDAL.cmd` compara la versión de tu `cdal.dll` con la versión más reciente (sin `cdal.dll`, ofrece instalar la más reciente). Cuando la tuya es la más reciente, dice `CDAL v<version> is installed, the newest release.` Si tu BSX no es el de esa versión, ofrece actualizarlo. Cuando respondes `Y` a una más nueva:

1. descarga el `CDAL-<version>.zip` de esa versión, y también `CDAL-BSX-<version>.zip` si tienes BSX (`cdal.dll` y `BSX.asi` deben venir de la misma versión), y comprueba los dos con su SHA-256 en GitHub;
2. copia tus `cdal.dll`, `BSX.asi`, `BSX.Lua.dll` y `BSX.Overlay.dll` antiguos en `bin64\CDAL\backup\<old version>`, para que puedas volver atrás copiándolos de nuevo;
3. instala los archivos nuevos. Mantiene tu `BSX\bsx.ini`, `BSX\plugins\BSX.Overlay.dll.ini`, y los datos de CDAL que instaló esta herramienta, que son al menos tan nuevos como los de la versión.

Solo necesitas una versión más nueva cuando la página de un mod la pide, por ejemplo «Requires CDAL 0.7». Saltarla no pasa nada. Las actualizaciones automáticas nunca instalan una versión: solo muestran una notificación de que ha salido una.

El `Update CDAL.cmd` que venía con CDAL 0.7.0 o anterior no puede instalar versiones: solo dice que hay una. Para pasar de 0.7.0 a una versión más nueva, instala esa versión a mano una vez (descomprime su `CDAL-<version>.zip`, y `CDAL-BSX-<version>.zip` si tienes BSX, en `bin64`, sustituyendo los archivos antiguos). A partir de ahí, `Update CDAL.cmd` pregunta e instala las versiones por sí mismo.

### Cuando aún no hay datos para tu versión del juego

Después de un parche, `Update CDAL.cmd` consulta el estado de publicación en el [Hub](https://cdal-dev.github.io/status/).

| Dice | Qué significa |
|---|---|
| "CDAL data is being checked ..." | CDAL está comprobando los datos nuevos. |
| "CDAL data is being published ..." | El ZIP y el catálogo se están publicando. |
| "CDAL download verification failed ..." | Falló la verificación de una descarga. Vuelve a intentarlo más tarde. |
| "CDAL download status unknown ..." | No se puede confirmar la publicación. Vuelve a intentarlo más tarde. |

Tus mods pueden seguir funcionando con algunas funciones desactivadas. En el canal `#updates` de Discord encontrarás el enlace a la versión publicada en GitHub. Si `Update CDAL.cmd` no puede verificar la descarga, inténtalo más tarde.

### Actualizaciones automáticas

Para no tener que ejecutar `Update CDAL.cmd` tú mismo, activa una vez las actualizaciones automáticas:

1. Haz doble clic en `Keep CDAL updated.cmd` en `bin64\CDAL`. No necesita permisos de administrador.
2. A partir de entonces, cada dos horas mientras tengas la sesión de Windows iniciada, CDAL busca datos nuevos para tu versión del juego y los instala. Nunca actualiza mientras el juego está abierto, y nunca cambia `cdal.dll`.
3. Recibes una notificación de Windows cuando ha instalado datos nuevos, y una vez por versión del juego cuando aún no los hay. No promete cuándo saldrán los datos. Su registro es `bin64\CDAL\auto-update.log`.
4. Para desactivarlas, vuelve a hacer doble clic en `Keep CDAL updated.cmd` y escribe `Y`. O borra la tarea **CDAL data update** en el Programador de tareas de Windows.

## BSX (Public Alpha)

BSX (`0.7.2`, Public Alpha) es un cargador de plugins y entorno de scripts Lua hecho sobre CDAL. Instálalo solo cuando un mod o script lo pida. (`BSX.Overlay.dll` es experimental y viene desactivado por defecto.)

1. Abre **la misma versión** de la que vino tu `cdal.dll`, y descarga de ella `CDAL-BSX-<version>.zip`. La `<version>` debe coincidir con tu `CDAL-<version>.zip`.
2. Descomprímelo en `bin64`. Obtienes `BSX.asi` y una carpeta `BSX/` (`BSX.Overlay.dll` viene incluido y desactivado por defecto en `BSX/plugins/BSX.Overlay.dll.ini`).
3. Pon los plugins de BSX en `BSX/plugins` y los scripts de BSX Lua en `BSX/scripts`, como diga la página de cada mod.
4. Inicia el juego una vez y abre `bin64\BSX\bsx.log`. Muestra el arranque de BSX y cada plugin que cargó o desactivó, con el motivo.

Instala `cdal.dll` y `BSX.asi` de la misma versión. Un `BSX.asi` más nuevo necesita el `cdal.dll` correspondiente: con un `cdal.dll` más antiguo, Windows se niega a cargar `BSX.asi` y sus plugins, y BSX no registra nada. Si no hay ningún `bsx.log`, BSX no se cargó: comprueba primero el cargador ASI y luego que los dos archivos vengan de una misma versión. Más en la [guía de BSX](../../../bsx/README.md#installing) y la [guía de BSX Lua](../../../bsx/lua/README.md).

## ¿Algo va mal?

Haz doble clic en `Collect report.cmd` en `bin64\CDAL`. Comprime los registros necesarios y abre el formulario de informe de fallos con casi todo rellenado. Los pasos están en [REPORTING.md](../REPORTING.md).

Si el juego se bloqueó mientras CDAL estaba activo en él, CDAL dejó una nota del fallo en `bin64\CDAL`, llamada `crash-<date>-<time>-<number>.txt`. Dice dónde se bloqueó el juego, qué mods estaban en la ruta del código que falló, y enumera cada hook y parche con los sospechosos probables marcados con `<<`. Puede señalar sospechosos, no demostrar quién causó el fallo. La herramienta de informes la incluye. CDAL guarda las 5 notas más recientes. Para dejar de crearlas, crea un archivo vacío llamado `crash-notes.off` en `bin64\CDAL`.

## Si tu antivirus marca CDAL

`cdal.dll` y `BSX.asi` se cargan en el juego y cambian su código en memoria, como cualquier mod que hace hooks. Algunos antivirus marcan cualquier archivo que haga eso, así que un aviso sobre ellos suele ser una falsa alarma. Comprueba el archivo antes de fiarte:

1. Abre `bin64` en el Explorador de archivos, escribe `powershell` en la barra de direcciones y pulsa Intro.
2. Ejecuta `Get-FileHash cdal.dll` (o `Get-FileHash BSX.asi`).
3. Abre la versión que instalaste en la página de [versiones](https://github.com/cdal-dev/CDAL/releases). Sus notas terminan con una lista **SHA-256** (también en `SHA256SUMS.txt` allí). Compara el `Hash` que imprimió PowerShell con la línea de ese archivo. Las mayúsculas o minúsculas no importan.
4. **Coinciden:** el archivo es el que publicó CDAL. Restáuralo y permite solo ese archivo: en Seguridad de Windows, **Protección antivirus y contra amenazas**, **Historial de protección**, abre la entrada, **Acciones**, **Restaurar**. Otros antivirus tienen lo mismo en su cuarentena. No desactives el antivirus ni excluyas toda la carpeta del juego.
5. **No coinciden:** borra el archivo y vuelve a descargar CDAL, solo desde la página de versiones.

En cualquier caso, dinos qué antivirus marcó qué archivo (el formulario de informes de fallos o Discord), para que se pueda comunicar a ese fabricante como falso positivo. Microsoft acepta estos avisos en [microsoft.com/wdsi/filesubmission](https://www.microsoft.com/wdsi/filesubmission).
