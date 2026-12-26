# Servicio de clasificatoria

Cuentas, cola, salas ocultas, resultados, MMR, rankings y panel. Python 3.12 y SQLite, sin nada que instalar. El combate no
pasa por aquí. Guía, reglas y costes: `docs/port/clasificatorio_pal.md`.

- `core.py`: las reglas, sin red ni reloj propio. `server.py`: HTTP y panel. `panel.html`: el panel.
- `core.Lobbies` (`/v1/lobby`, `/v1/lobbies`): la lista de «Buscar salas», solo en memoria.
- `test.py`: pruebas. `copia.ps1`: baja una copia de la base de datos.
- `Dockerfile`: `docker build -t ranked . && docker run -v ranked:/data -p 8377:8377 ranked` (sin probar: aquí no hay Docker).
- `deploy/`: systemd y nginx para una máquina propia (sin probar).

Los secretos (`ADMIN_KEY`, `TURN_KEY_TOKEN`, `CF_ANALYTICS_TOKEN`, `TURN_SECRET`) son variables de entorno del servicio; nunca van en estos archivos.
