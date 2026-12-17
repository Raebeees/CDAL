<!-- translated from ENROLL.md @ 23f3a30e -->
# Inscribir un mod: su estado tras cada actualización del juego

> Esta página se tradujo automáticamente. La [versión en inglés](../ENROLL.md) es la referencia; avisa de un error en #porting-help en el Discord de CDAL.

Inscribir un mod le dice a CDAL qué ID necesita cada función de tu mod. Después de cada actualización del juego, CDAL calcula si tu mod sigue funcionando, pierde algunas funciones o se rompe, y lo muestra en #mod-status en el servidor de Discord de CDAL, en [CDAL & BSX Hub](https://cdal-dev.github.io/status/) y en [mods.md](../../reference/mods.md). Inscribirlo no cambia cómo funciona tu mod, y tras una actualización del juego un mod en CDAL no necesita nada de ti ([qué pasa cuando el juego se actualiza](GAME_UPDATES.md)).

## Inscribe tu mod

1. Abre tu port en CDAL Studio y haz clic en **Inscribir**. Studio lee cada llamada `require()` de tu código como una función.
2. Comprueba el nombre del mod y tu nombre tal como los conocen los jugadores. Ponle a cada función un nombre que conozcan los jugadores («Mitad de daño», no `InstallHalfDamage`) y marca **Principal** en una función sin la cual el mod no tiene sentido.
3. Haz clic en **Copiar el código de inscripción y abrir Discord**. En #mod-status, haz clic en **Enroll my mod**, pega el código y envíalo. No necesitas cuenta de GitHub, Python ni ID de usuario: el bot añade tu ID de Discord si quieres un mensaje cuando cambie el estado de tu mod.

El Staff lo pasa, y te avisamos cuando tu mod esté añadido. El enlace **usa el formulario de GitHub** de Studio es la otra forma.

**Sin Studio**, ejecuta esto desde la carpeta del SDK y pega lo que imprime en el mismo formulario de Discord:

```
tools\cdal-studio.exe enroll <your mod's source> --name "My Mod" --author myname --code
```

Vuelve a inscribirlo cuando una función empiece a usar otros ID. Cada campo del archivo, el comando de Python, los scripts de BSX Lua y la mención opcional de Discord están en [la referencia de inscripción](../../reference/ENROLLMENT.md) (en inglés).

## Qué significa el estado

| | Estado | Significa |
|---|---|---|
| ✅ | sigue funcionando | Todas las funciones están activas. |
| ⚠️ | en parte | Algunas funciones están desactivadas. El resto del mod funciona. |
| ❌ | roto | Una función **principal** está desactivada, o más de la mitad de las funciones lo están. |
| ⏳ | esperando comprobación de BSX | Plugin BSX o script BSX Lua cuyos ID de CDAL se resolvieron, esperando la confirmación `bsx_checked` en el juego para ese build. |
| ❔ | sin resultado | CDAL aún no tiene datos para ese build del juego. |

El estado solo cuenta los ID de CDAL, según la propia comprobación del juego que hace CDAL. Las direcciones de tu propio [paquete de direcciones](../PACKS.md), los archivos de datos del juego modificados y las disposiciones de estructuras tienes que comprobarlos tú tras una actualización del juego.
