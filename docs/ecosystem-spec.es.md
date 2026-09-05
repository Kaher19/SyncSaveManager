<!-- Snapshot of https://claude.ai/artifact/MBwiAxMBGTe9Ajy4zk5n6y (rev 12, 2026-12-06). The Claude Doc is the source of truth; re-export if it changes. -->

# SyncSaveManager: especificación del ecosistema

Nombre definitivo: SyncSaveManager (ver sección 20). Documento de contexto para generar un plan o spec de implementación.

## 1. Resumen

SyncSaveManager sincroniza partidas guardadas entre una consola Nintendo Wii con Homebrew Channel y el emulador Dolphin en una PC, por red local, sin sacar la tarjeta SD ni usar FTP manual. Se compone de dos programas:
- syncsavemanager-desktop (Rust): servicio/aplicación de escritorio que conoce las partidas de Dolphin, se anuncia en la red y atiende peticiones.
- syncsavemanager-wii (C/C++ con devkitPPC + libogc): aplicación homebrew que descubre la PC (o recibe una IP manual), lista partidas de ambos lados y las transfiere.

La experiencia buscada es parecida a la de un dispositivo que se detecta solo en la red: abres la app de PC, abres la app en la Wii, y la Wii encuentra a la PC.

## 2. Objetivos y no-objetivos

### Objetivos
- Listar las partidas de Dolphin (en la PC) y las de la Wii.
- Copiar partidas en ambas direcciones: Wii → PC y PC → Wii.
- Descubrimiento automático en LAN, con entrada manual de IP como alternativa.
- Detectar cambios y conflictos sin depender de fechas de modificación.
- Crear respaldos antes de cualquier sobrescritura.
- Emparejamiento con código para que no cualquier equipo de la red pueda leer o escribir partidas.

### No-objetivos (primera versión)
- Sincronización en la nube fuera de la LAN (se puede lograr aparte poniendo la carpeta de Dolphin en Syncthing, Dropbox, etc.).
- Partidas de GameCube, Virtual Console o WiiWare no estándar.
- Gestión de Miis.
- Soporte para Wii U en modo nativo (vWii podría funcionar, pero no es objetivo).
- Interfaz gráfica avanzada en la Wii (la v1 usa consola de texto).

## 3. Contexto técnico

### 3.1 Dónde viven las partidas

En ambos lados la estructura de una partida de Wii es:

`title/00010000/<ID en hexadecimal>/data/`
- `<ID>` son los 4 caracteres ASCII del código de juego convertidos a hexadecimal. Ejemplo: `RSPE` (Wii Sports, región NTSC-U) → `52535045`.
- La región importa: `RSPE` y `RSPP` son partidas distintas e incompatibles entre sí.
- En Dolphin es una carpeta normal en `<Carpeta de usuario>/Wii/title/00010000/<ID>/data/`.
- En la Wii es la NAND, accesible con ISFS (`/title/00010000/<ID>/data/`).

### 3.2 Por qué no se usa `data.bin`

El formato `data.bin` (el que exporta Savegame Manager GX y el de la copia a SD) va cifrado y firmado con claves ligadas a la consola. Ese formato complica la importación, sobre todo desde Dolphin hacia la Wii real, porque requiere volver a firmar.

Al leer y escribir por ISFS, la Wii entrega y recibe los archivos ya descifrados, que es el mismo formato que usa Dolphin en su carpeta `Wii/`. Por eso SyncSaveManager transfiere los archivos tal cual, sin pasar por `data.bin`.

Suposiciones a verificar durante la implementación:
- Que ISFS con el IOS elegido permita escribir en `/title/00010000/<ID>/data/` (normalmente requiere un IOS con permisos de NAND, como IOS58 con `<ahb_access/>` en el `meta.xml` de la app).
- Que los atributos de archivo (propietario, grupo, permisos) en ISFS se conserven o se reasignen correctamente al escribir.
- Que la carpeta de guardado ya exista en el destino. Si el juego nunca se ha guardado en ese lado, hay que crearla (jugando y guardando una vez, o copiando también `banner.bin`).
- Que pocos juegos ligan datos al ID de la consola; estos pueden fallar al moverse entre consolas o Dolphin. Se prueba juego por juego.

### 3.3 Carpeta de usuario de Dolphin (a verificar por SO)
- Windows: `Documentos\Dolphin Emulator` o `%APPDATA%\Dolphin Emulator`.
- Linux: `~/.local/share/dolphin-emu` (o la ruta del Flatpak, si aplica).
- macOS: `~/Library/Application Support/Dolphin`.
- Modo portable: carpeta `User` junto al ejecutable de Dolphin.

La app debe detectar estas rutas y ofrecer un selector manual.

## 4. Licencias
- Savegame Manager GX (Dj_Skual) está bajo GPLv2 según su página en SourceForge, y es una modificación del Savegame Manager de Waninkoko; GameBrew lo marca como licencia "Mixed". No es MIT. Antes de reutilizar código hay que revisar el archivo `LICENSE` de la rama concreta.
- Si `sync``savemanager``-wii` copia código de Savegame Manager GX, debe publicarse como GPLv2.
- `sync``savemanager``-desktop` es un programa independiente que solo se comunica por red, así que puede tener otra licencia.
- Decisión recomendada: escribir el acceso a ISFS y la red directamente con libogc, sin copiar código de Savegame Manager GX, y usarlo solo como referencia de funcionamiento. Revisar además la licencia de libwiigui si se usa para una GUI futura.

## 5. Arquitectura
```
[Wii: syncsavemanager-wii (C, libogc)]  <--- TCP --->  [PC: syncsavemanager-desktop (Rust)]
            |                                           ^
            '------ UDP broadcast (descubrimiento) -----'
```

### 5.1 Descubrimiento

Se usa un broadcast UDP propio (más simple que implementar mDNS en la Wii):
- `sync``savemanager``-desktop` escucha en UDP, puerto 48200 (valor provisional).
- `sync``savemanager``-wii` envía `SYNC``SAVEMANAGER``_HELLO v1` a `255.255.255.255:48200`.
- La PC responde con un datagrama que contiene: versión del protocolo, nombre del equipo y puerto TCP.
- La Wii toma la IP de origen del datagrama.
- Si no hay respuesta en unos segundos, se ofrece un campo para introducir la IP a mano.

Alternativa futura: mDNS/DNS-SD (`mdns-sd` en Rust). Requeriría implementarlo sobre el stack de red de libogc.

### 5.2 Protocolo TCP (borrador)

Puerto TCP provisional: 48201. Se priorizan mensajes simples de parsear en C: comandos de una línea ASCII terminados en `\n`, seguidos de payload binario cuando corresponda.

| Comando | Dirección | Descripción |
|---|---|---|
| `AUTH <nonce>` / `AUTHOK <hmac>` | ambos | Desafío-respuesta con el código de emparejamiento. |
| `LIST` | Wii → PC | La PC devuelve una línea por juego: `<ID4> <hash> <nº archivos> <bytes>`. |
| `GET <ID4>` | Wii → PC | La PC envía los archivos de `data/` del juego. |
| `PUT <ID4>` | Wii → PC | La Wii envía los archivos; la PC respalda antes de escribir. |
| `MANIFEST <ID4>` | ambos | Devuelve la lista de archivos con ruta relativa, tamaño y hash. |
| `BYE` | ambos | Cierra la sesión. |

Cada archivo se transfiere como: ruta relativa (UTF-8 o ASCII), tamaño en bytes, hash SHA-256 y los bytes. Se verifica el hash al recibir. Los errores se devuelven como `ERR <código> <mensaje>`.

El formato exacto (JSON, texto o binario) se puede ajustar en la fase de spec; lo importante es mantener el parsing sencillo en el lado C.

## 6. Modelo de datos y sincronización

### 6.1 Problema de las fechas

La NAND de la Wii no guarda fechas de modificación de forma útil, así que no se puede decidir "cuál es más reciente" por mtime. Se usa un manifiesto con hashes.

### 6.2 Manifiesto de sincronización

Para cada juego sincronizado se guarda el hash del contenido en la última sincronización exitosa (hash combinado de todos los archivos de `data/`, calculado sobre rutas ordenadas). Se almacena en ambos lados:
- PC: archivo de estado en el directorio de datos de la app.
- Wii: archivo pequeño en la SD, por ejemplo `apps/``sync``savemanager``/state.txt`.

### 6.3 Algoritmo

Sea `H_pc`, `H_wii` el hash actual de cada lado y `H_base` el hash de la última sincronización:
- `H_pc == H_wii`: sin cambios, nada que hacer.
- `H_pc != H_base` y `H_wii == H_base`: solo cambió la PC → copiar PC → Wii.
- `H_wii != H_base` y `H_pc == H_base`: solo cambió la Wii → copiar Wii → PC.
- Ambos distintos de `H_base` (o no existe `H_base`): conflicto. Se pide elegir dirección al usuario, mostrando información de contexto (tamaño, fecha del lado PC, número de archivos).

Tras una copia exitosa y verificada, se actualiza `H_base` en ambos lados.

### 6.4 Respaldos
- Antes de sobrescribir en la PC: copia de la carpeta `data/` en un directorio de respaldos con marca de tiempo.
- Antes de sobrescribir en la Wii: copia de la partida actual a la SD (por ejemplo `apps/``sync``savemanager``/backups/<ID4>/<fecha>/`).
- Política de retención configurable (por ejemplo, últimas N copias por juego).

## 7. Componente: syncsavemanager-desktop (Rust)

Responsabilidades
- Detectar y permitir elegir la carpeta de usuario de Dolphin.
- Listar `Wii/title/00010000/*/data` y traducir el ID hexadecimal a las 4 letras ASCII.
- Mostrar nombres de juego (opcional, con GameTDB).
- Servir descubrimiento UDP y el servidor TCP.
- Calcular hashes, gestionar manifiestos y respaldos.
- Avisar si Dolphin está abierto y rechazar o posponer escrituras mientras lo esté, para no corromper archivos.
- Mostrar y regenerar el código de emparejamiento.

Crates sugeridos: `tokio`, `serde`, `sha2`, `hmac`, `walkdir`, `dirs`, `tracing`. La interfaz puede empezar como CLI/servicio con icono de bandeja y evolucionar a GUI (`egui`, `tauri` u otra).

## 8. Componente: syncsavemanager-wii (C/C++)

Toolchain: devkitPPC + libogc. No se usa Rust en la Wii por la complejidad de la cadena de herramientas.

Responsabilidades
- Inicializar red (`net_init()`), sockets BSD de libogc, UDP broadcast y TCP.
- Listar juegos en `/title/00010000/` con `ISFS_ReadDir`.
- Leer y escribir archivos con `ISFS_Open/Read/Write/Close`, y crear carpetas con `ISFS_CreateDir` si hace falta.
- Calcular hashes SHA-256 con una implementación incluida en el proyecto.
- Guardar estado y respaldos en la SD.
- Interfaz de consola de texto (`CON_Init`) en la v1; GUI opcional más adelante.
- Entrada manual de IP y del código de emparejamiento.

Empaquetado: carpeta `apps/``sync``savemanager``/` con `boot.dol`, `meta.xml` (con `<ahb_access/>` si se necesita) e `icon.png`, para ejecutarse desde Homebrew Channel.

## 9. Seguridad
- Todo el tráfico es solo LAN; no se expone nada a Internet.
- Código de emparejamiento de 6 dígitos generado en la PC, introducido una vez en la Wii y usado como secreto compartido en un desafío HMAC-SHA256. Sin autenticación correcta, el servidor no responde a `LIST/GET/PUT`.
- Validación de rutas: rechazar `..`, rutas absolutas y nombres que escapen de la carpeta `data/` del juego.
- Límites de tamaño y número de archivos por partida para evitar abusos o corrupción.
- El tráfico no va cifrado en la v1; se documenta como limitación (red doméstica de confianza).

## 10. Manejo de errores
- Pérdida de conexión a mitad de transferencia: no se aplica nada en el destino hasta verificar todos los hashes (escribir en directorio temporal y mover al final cuando sea posible).
- Partida inexistente en el destino: informar al usuario cómo crearla (jugar y guardar una vez) o crear la estructura necesaria.
- Región o ID incompatible: mostrar el juego como no sincronizable.
- Dolphin abierto: mensaje claro y reintento.

## 11. Hitos
- Servidor Rust: `LIST` y `GET` sobre la carpeta de Dolphin, probado con `nc` o un script.
- Cliente Wii mínimo: consola de texto, descubrimiento UDP y descarga de un juego a la NAND.
- Subida y sincronización: `PUT`, manifiesto, detección de conflictos y respaldos.
- Seguridad: emparejamiento y validación de rutas.
- Comodidad: GUI, nombres de juego, sincronización de varios juegos a la vez, configuración.

## 12. Criterios de aceptación (v1)
- Desde la Wii se descubre la PC sin escribir la IP en una red doméstica típica.
- Se puede copiar una partida de la Wii a Dolphin y abrirla en el emulador.
- Se puede copiar una partida de Dolphin a la Wii y cargarla en el juego real.
- Ante un conflicto, no se sobrescribe nada sin confirmación y siempre queda respaldo.
- Rutas maliciosas o clientes sin emparejar son rechazados.

## 13. Preguntas abiertas
- ¿Qué IOS exacto da escritura estable a `/title/00010000/` en las consolas objetivo (Wii, Wii Mini, vWii)?
- ¿Formato final del protocolo (texto, binario o JSON)?
- ¿Se necesita preservar atributos ISFS (propietario, permisos) y cómo asignarlos al crear partidas nuevas?
- ¿Qué juegos ligan datos al ID de consola y cómo se detectan?
- ¿Se agrega cifrado (TLS o similar) en versiones posteriores?

## 14. Referencias
- Savegame Manager GX (SourceForge, GPLv2) y GameBrew, como referencia funcional.
- libogc / devkitPro, para red, ISFS y consola.
- Documentación de Dolphin sobre la estructura de la NAND y la carpeta de usuario.
- GameTDB, para nombres de juegos por ID.

## 15. Nube (Google Drive)

Esta sección añade una réplica en la nube a la sincronización Wii ↔ PC. Las secciones 15 a 18 prevalecen sobre las anteriores donde haya diferencias (en concreto, sobre la entrada manual de IP de 5.1 y el código de emparejamiento escrito de la sección 9).

### 15.1 Principio de diseño

La nube se conecta solo desde la PC. La Wii nunca habla con Google: hacer OAuth y HTTPS moderno desde un homebrew de Wii sería impráctico. La PC actúa como centro (hub) y toda la lógica de decisión vive en `sync``savemanager``-desktop` (Rust); la app de Wii es un cliente delgado que muestra estados y ejecuta transferencias.
```
Wii  <--LAN-->  syncsavemanager-desktop (Rust)  <--HTTPS-->  Google Drive
                        |
                  Carpeta de Dolphin
```

### 15.2 Dónde se guarda en Drive
- Recomendado: carpeta visible `Sync``SaveManager` en el Drive del usuario, con el scope `drive.file` (acceso solo a los archivos creados por la propia app). El usuario puede ver y descargar sus partidas.
- Alternativa: `appDataFolder` con el scope `drive.appdata` (no sensible). La carpeta queda oculta para el usuario y otras apps, no se ve en la interfaz de Drive y se borra si el usuario desinstala la app o la elimina manualmente.

### 15.3 Autenticación (una sola vez, en la PC)
- Flujo OAuth de aplicación de escritorio: se abre el navegador, el usuario elige su cuenta y acepta, y la redirección a `localhost` devuelve el código (con PKCE).
- El token de actualización se guarda en el almacén seguro del sistema operativo (por ejemplo con el crate `keyring`), nunca en texto plano.
- No se hace ninguna autenticación en la Wii ni se escribe ningún texto en ella.

### 15.4 Formato en la nube

Por cada juego:
- `Sync``SaveManager``/<ID4>/save.zip` (opcionalmente cifrado).
- `Sync``SaveManager``/<ID4>/manifest.json` con: `schema_version`, `game_id`, `content_sha256`, `blob_md5`, `size`, `file_count`, `updated_at`, `origin_device` y `revision`.
- El `content_sha256` también se guarda como propiedad personalizada del archivo en Drive (`appProperties`), para poder consultar el estado de todos los juegos con una sola petición de listado, sin descargar nada.

### 15.5 Verificación con hash
- Hash canónico (`content_sha256`): SHA-256 calculado sobre la lista de archivos de `data/` ordenada por ruta, incluyendo ruta, tamaño y bytes de cada uno. No depende del zip, así que dos copias idénticas dan siempre el mismo hash aunque el zip cambie.
- MD5: se usa solo como comprobación de integridad de la subida y descarga, comparándolo con el `md5Checksum` que la API de Drive devuelve para archivos binarios (a verificar en la implementación).
- Tras cada transferencia se vuelve a calcular el hash en el destino y se compara. Un juego solo se marca como «al día» si esa verificación coincide.

### 15.6 Réplicas y estados

Hay tres réplicas (Wii, PC/Dolphin y nube) y un hash base por juego (`H_base`, el de la última sincronización verificada). La PC calcula el estado de cada juego así:

| Condición | Estado | Acción automática |
|---|---|---|
| `H_wii = H_pc = H_nube` | Al día | Ninguna |
| Solo la Wii difiere de `H_base` | Pendiente de subir (Wii → PC → nube) | Copiar y subir |
| Solo la PC difiere de `H_base` | Pendiente de subir (PC → nube y PC → Wii) | Subir y copiar a la Wii |
| Solo la nube difiere de `H_base` | Pendiente de bajar (nube → PC → Wii) | Descargar y copiar |
| Dos o más réplicas difieren de `H_base` con contenidos distintos | Conflicto | Preguntar al usuario |
| No existe `H_base` y los hashes difieren | Conflicto | Preguntar al usuario |
| Nube no disponible | Sin conexión a la nube | Trabajar solo Wii ↔ PC y poner la subida en cola |

Regla de oro: nunca se resuelve un conflicto automáticamente y siempre se crea un respaldo antes de sobrescribir (sección 6.4).

### 15.7 Cuándo sincroniza la PC
- Al cerrar Dolphin (detección del proceso más observación de la carpeta de partidas con espera de unos segundos para agrupar cambios).
- Al abrir `sync``savemanager``-desktop` (se consulta la nube y se bajan las novedades).
- Después de recibir cada `PUT` desde la Wii.
- De forma periódica, con un intervalo configurable.
- Si no hay internet, los cambios se guardan en una cola y se envían al volver la conexión.

### 15.8 Cifrado opcional

Si el usuario lo activa, la PC genera una clave aleatoria, la guarda en el almacén seguro y ofrece exportarla como archivo de recuperación. Los zips se cifran antes de subirse, así que Google solo almacena datos opacos. Sin la clave no se pueden recuperar las partidas, y esto debe avisarse claramente al activarlo.

### 15.9 Errores de nube
- Token revocado o caducado: estado «Sin sesión», visible en ambas interfaces, y la PC ofrece volver a iniciar sesión con un clic.
- Cuota excedida o límite de peticiones: reintentos con espera creciente y aviso en la interfaz.
- Archivo remoto modificado durante la subida: se cancela, se vuelve a calcular el estado y, si procede, se marca como conflicto.

## 16. Experiencia de usuario: mínimo input

### 16.1 Principios
- Cero texto escrito en la Wii. Todo se maneja con el mando (puntero, A, B, cruceta).
- Un clic en la PC para cada acción que requiera intervención.
- Todo lo seguro se hace solo. Solo se pide intervención en conflictos, en el emparejamiento inicial y en errores que el sistema no pueda resolver.
- Siempre se informa de lo que se hizo (resumen al final de cada sincronización).

### 16.2 Configuración inicial (una sola vez)
- En la PC: instalar y abrir `sync``savemanager``-desktop`, que detecta la carpeta de Dolphin (con selector si no la encuentra).
- En la PC: pulsar Conectar con Google Drive y aceptar en el navegador.
- En la PC: pulsar Permitir nueva consola.
- En la Wii: abrir SyncSaveManager desde Homebrew Channel.
- Comprobar que el mismo código corto aparece en ambos lados y pulsar Aprobar en la PC (ver 16.3).

A partir de ahí, abrir la app en la Wii es suficiente.

### 16.3 Emparejamiento sin escribir (sustituye al código de 6 dígitos de la sección 9)
- El emparejamiento solo se inicia desde la PC con el botón Permitir nueva consola, que abre una ventana de unos 2 minutos. Fuera de esa ventana, la PC rechaza consolas desconocidas.
- La Wii y la PC realizan un intercambio de claves y muestran un código corto de comparación (por ejemplo 4 símbolos o colores). El usuario solo verifica visualmente que coinciden y pulsa Aprobar en la PC.
- Tras aprobar, ambos lados guardan un secreto compartido (en la SD de la Wii y en el almacén seguro de la PC) que se usa en el desafío HMAC de las sesiones siguientes.
- La PC mantiene la lista de consolas emparejadas y permite revocar cualquiera con un clic.
- El protocolo exacto de intercambio de claves queda por definir; el requisito es que no exija escribir nada y que resista a un tercero en la red.

### 16.4 Descubrimiento sin escribir (sustituye a la entrada manual de IP de la sección 5.1)
- La Wii intenta primero la última IP conocida y, en paralelo, el broadcast UDP.
- Si ninguna responde, muestra un mensaje claro («Abre SyncSaveManager en tu PC y comprueba que ambas están en la misma red») con reintento automático.
- Como último recurso, ofrece un selector de IP con la cruceta (sin teclado de texto), para redes que bloquean el broadcast.

### 16.5 Flujo diario en la Wii
- Abrir la app: descubre la PC, autentica de forma silenciosa y descarga la lista de estados.
- Muestra la pantalla de estado (sección 17).
- Ejecuta automáticamente las acciones seguras del modo elegido.
- Presenta un resumen, por ejemplo: «3 al día · 1 subido · 1 bajado · 1 conflicto».
- Solo si hay conflictos, abre la pantalla de resolución.

La app de Wii no puede ejecutarse en segundo plano, por lo que la Wii solo se actualiza al abrirla. Conviene abrirla tras jugar para subir los cambios, y también antes de jugar para recibir los de otros dispositivos.

### 16.6 Resolución de conflictos con botones

Se muestran dos tarjetas lado a lado, Versión de la Wii y Versión de la PC/nube, con tamaño, número de archivos y, cuando existan, fecha y dispositivo de origen (tomados del manifiesto de la nube, porque la NAND de la Wii no guarda fechas). Botones: A usar la de la Wii, B usar la de la nube/PC, 1 decidir después. Cualquiera de las dos primeras opciones crea antes un respaldo de la versión que se va a reemplazar.

### 16.7 Modos de sincronización (se cambian desde la PC; la Wii los muestra)
- Automático (por defecto): ejecuta las acciones seguras y pregunta solo en conflictos.
- Preguntar siempre: muestra cada acción antes de ejecutarla.
- Solo respaldar: sube las partidas a la nube, pero nunca sobrescribe las de la Wii ni las de Dolphin.

### 16.8 Actualizaciones en la Wii
- Metadatos: la PC cachea nombres de juegos y carátulas (por ejemplo desde GameTDB) y los envía a la Wii, que así no necesita internet.
- Actualización de la propia app: la respuesta de descubrimiento incluye `app_version` y `app_sha256`. Si la PC tiene empaquetada una versión más nueva de `boot.dol`, la Wii muestra «Actualización disponible» y se instala con un solo botón (o automáticamente, según el modo). El proceso: descargar con `GETAPP` a `boot.dol.new` en la SD, verificar el SHA-256, conservar el anterior como `boot.dol.bak`, reemplazar y relanzar desde Homebrew Channel.
- Riesgo conocido: una PC emparejada podría enviar un ejecutable a la Wii. Se acepta en la v1 por ser una red doméstica con emparejamiento aprobado; para versiones posteriores se recomienda firmar el binario (por ejemplo con Ed25519) y verificar la firma en la Wii.

## 17. Estado visible en ambas interfaces

### 17.1 Estado global de la nube

Una barra superior en la app de PC y en la pantalla principal de la Wii muestra siempre:
- Estado: Activa, Desactivada, Sin sesión, Sin conexión o Error.
- Última sincronización verificada: por ejemplo «hace 5 min».
- Modo de sincronización.
- En la PC, además, la cuenta conectada; en la Wii se omite el correo por privacidad.

La Wii muestra el estado de forma informativa y la activación o desactivación de la nube se hace desde la PC (la PC es la única que tiene la sesión de Google).

### 17.2 Estado por juego

Cada juego se muestra con icono + color + texto (para no depender solo del color):

| Estado | Indicador | Significado |
|---|---|---|
| Al día | ✔ verde | Wii, PC y nube tienen el mismo hash, verificado en esta sesión |
| Pendiente de subir | ↑ azul | Hay cambios locales sin enviar a la nube |
| Pendiente de bajar | ↓ azul | La nube tiene una versión más reciente |
| Conflicto | ⚠ naranja | Distintas versiones; requiere decisión |
| No verificado | ? gris | No se pudo confirmar el hash (sin nube o resultado antiguo) |
| Sin nube | ☁✖ gris | Nube desactivada o sin sesión; solo se sincroniza Wii ↔ PC |

Cada fila incluye el nombre del juego, el ID de 4 letras y, de forma opcional, los primeros 8 caracteres del hash para comprobación visual.

### 17.3 Una sola fuente de verdad

Para que ambas interfaces muestren siempre lo mismo, el estado se calcula únicamente en la PC:
- `STATUS`: devuelve el estado global de la nube (`CLOUD <estado> <hora_última_sync>`) y el modo.
- `LIST` (ampliado): una línea por juego con `<ID4> <hash_pc> <hash_nube> <hash_base>`.
- `CHECK <ID4> <hash_wii> <hash_base_wii>`: la Wii envía sus hashes y la PC responde `OK <estado> <acción_sugerida>`.

La Wii calcula solo el hash de sus propios archivos y lo envía; la decisión no se duplica en C.

### 17.4 Actualización del estado
- PC: se refresca en vivo (observación de carpetas, eventos de la nube, tras cada sincronización).
- Wii: se refresca al abrir la app, tras cada acción y con un botón Actualizar.
- «Al día» solo se muestra si la verificación se hizo recientemente; si ha pasado mucho tiempo o la nube no responde, se degrada a «No verificado».

## 18. Criterios de aceptación y hitos adicionales

### 18.1 Criterios de aceptación
- El emparejamiento y el uso diario no requieren escribir texto en la Wii; en la PC basta con clics.
- Tras conectar Google Drive una vez, la subida y bajada de partidas ocurre sin más intervención, salvo conflictos.
- Ambas interfaces muestran el mismo estado por juego y el mismo estado global de la nube.
- Un juego solo aparece como «Al día» si el hash coincide en las tres réplicas tras una verificación reciente.
- Un conflicto nunca se resuelve sin confirmación y siempre deja un respaldo.
- La app de Wii puede actualizarse a sí misma con un botón y mantiene una copia para volver atrás.

### 18.2 Hitos adicionales
- Nube básica: OAuth de escritorio, subida y bajada de un juego, manifiesto y hash verificado contra Drive.
- Estados: cálculo de los tres hashes y de la tabla de estados, con `STATUS`, `LIST` ampliado y `CHECK`.
- UX sin texto: emparejamiento por comparación de código, memoria de la última IP y pantalla de resolución de conflictos con botones.
- Automatización en PC: detección de cierre de Dolphin, cola offline y sincronización periódica.
- Actualización de la app de Wii: `GETAPP`, verificación, reemplazo y reversión.

### 18.3 Preguntas abiertas adicionales
- ¿Protocolo concreto de emparejamiento sin escribir (intercambio de claves y longitud del código de comparación)?
- ¿Se usará `drive.file`, `appDataFolder` o ambos?
- ¿Qué política de verificación y de caducidad del estado «Al día» es adecuada para la Wii?
- ¿Cómo se distribuye la actualización del propio `sync``savemanager``-desktop` y del `boot.dol` empaquetado?
- ¿Qué reglas de verificación de Google aplican si la app se distribuye a otros usuarios?

## 19. Interfaz gráfica de la Wii con libgui

Esta sección reemplaza las menciones anteriores a una interfaz de consola de texto en la v1 (secciones 2, 8 y 11) y a libwiigui (secciones 4 y 8). La app de Wii usará libgui (repositorio: github.com/dborth/libgui; documentación de la API: dborth.github.io/libgui). No debe confundirse con libwiigui, que se nombró antes.

### 19.1 Qué es libgui y por qué encaja
- Biblioteca de GUI para GameCube, Wii y Wii U, creada para estructurar interfaces complejas. Es la base de la interfaz de Snes9x GX, FCE Ultra GX y Visual Boy Advance GX.
- Un único código fuente para las tres consolas, con la misma jerarquía de clases (`GuiElement`, `GuiWindow`, `GuiButton`, etc.).
- Capa de abstracción de hardware: el núcleo de la biblioteca no incluye cabeceras de plataforma; vídeo, audio, entrada, almacenamiento, hilos y logging están detrás de interfaces (`Platform`, `VideoDriver`, `InputDriver`, `FileSystemDriver`, `ThreadDriver`, `Logger`).
- Incluye widgets completos, entrada unificada para todos los mandos, hilos, logging y detección de almacenamiento. Todo lo que SyncSaveManager necesita para una interfaz sin escribir texto.

### 19.2 Requisitos, licencia y versión
- Toolchain: devkitPPC + libogc2 (no la libogc clásica). Dependencias según su guía Building: `libsmb2` en todas las plataformas (se requiere aunque SyncSaveManager no use SMB); `libmocha` y `libdvm` solo aplican a Wii U. Compilación para Wii: `make -f Makefile.wii`. La sección 8 queda actualizada en este sentido.
- Licencia: el README indica que está bajo GPL, sin precisar la versión. Hay que revisar el archivo `LICENSE`. Consecuencia: `sync``savemanager``-wii` debe publicarse bajo una GPL compatible. Si también se reutiliza código de Savegame Manager GX (GPLv2, sección 4), hay que confirmar que las versiones sean compatibles (GPLv2 solo y GPLv3 no lo son entre sí).
- Recursos de la plantilla: el arte y la música de la plantilla de libgui tienen créditos propios (artwork de mvit, música de Peter de Man). No reutilizarlos sin revisar su licencia; SyncSaveManager debe llevar sus propios recursos.
- Versión: la biblioteca tuvo una refactorización grande en la 2.00 (septiembre de 2026) y la 2.01 (octubre de 2026) cambió, por ejemplo, la firma de `Platform::init()`. Se recomienda anclar un commit o etiqueta concreta (submódulo de git) y no seguir la rama principal.

### 19.3 Punto de partida

Partir de la plantilla `source/demo.cpp` de libgui, que muestra la secuencia completa de arranque y cierre: crear la plataforma, dimensionar el búfer de decodificación de imágenes, crear el renderizador de fuentes y la tabla de cadenas, iniciar el audio y el hilo que vigila los dispositivos de almacenamiento, ejecutar los menús, unir los hilos y salir. Los archivos `menu.cpp` y `filebrowser.cpp` de la plantilla son ejemplos de pantallas y no forman parte de la biblioteca: se copia el patrón, no se depende de ellos.

Estructura propuesta de `sync``savemanager``-wii`:
```
syncsavemanager-wii/
├── third_party/libgui/     # submódulo anclado a un commit
├── data/                   # PNG, fuentes, archivo .lang, sonidos
└── source/
    ├── main.cpp            # basado en demo.cpp
    ├── ui/                 # pantallas (sección 19.5)
    ├── net/                # descubrimiento UDP y protocolo TCP
    ├── nand/               # acceso a ISFS
    ├── sync/               # hash y archivo de estado
    └── i18n/               # cadenas es/en
```

### 19.4 Para qué se usa cada parte de libgui

| Componente de libgui | Uso en SyncSaveManager |
|---|---|
| `Platform` y `PlatformConfig` | Inicializar la plataforma con un lienzo de diseño de 640×480. Consultar `getStatus()`, `shouldExit()` y `getSystemEvent()` en el bucle principal, y cerrar con `requestExit()`. |
| `GuiWindow` | Contenedor de cada pantalla, con foco y navegación entre elementos. |
| `GuiButton`, `GuiImage`, `GuiText` | Botones (Sincronizar todo, Actualizar, Aprobar, Usar esta versión), iconos de estado (✔ ↑ ↓ ⚠ ? ☁✖ de la sección 17.2) y etiquetas. |
| `GuiOptionBrowser` | Lista paginada de juegos con su estado por fila. |
| `GuiTrigger` | Acciones Aceptar y Cancelar resueltas de forma automática según el tipo de mando; se usa para A, B y el botón 1 de la sección 16.6. |
| `GuiKeyboard` | No se usa. El requisito de cero texto (16.1) lo excluye. El selector de IP de último recurso (16.4) se construye con `GuiButton` y la cruceta. |
| `GuiFileBrowser` | No se usa en la v1. Posible uso futuro para elegir la carpeta de respaldos en SD o USB. |
| `GuiTextTranslator` y archivo `.lang` | Textos en UTF-8 cargados desde un blob binario compacto, para ofrecer español e inglés sin textos fijos en el código. |
| `GuiImageData` (PNG) | Iconos y carátulas. El búfer de decodificación se dimensiona una sola vez al arrancar. |
| `GuiSound` | Sonidos opcionales de éxito, error y conflicto. Prioridad baja. |
| `Thread`, `Mutex`, `Cond` | Red, cálculo de hashes y acceso a ISFS en hilos de trabajo, con parada cooperativa. |
| `Logger` (con `-DLOGGING_ENABLED=1`) | Registro de depuración con salida por UDP, de modo que `sync``savemanager``-desktop` pueda recibir los registros de la Wii en la PC durante el desarrollo. |
| `FileSystemDriver` | Detectar inserción o extracción de la SD (y USB) para el archivo de estado, los respaldos y las actualizaciones de la app. |
| `InputDriver` | Puntero IR de la Wiimote, Nunchuk, Classic Controller y mando de GameCube, con la misma interfaz. Vibración (rumble) opcional en conflictos y errores. |
| Compatibilidad SMB (`libsmb2`) | No se usa en la v1. Posible transporte alternativo futuro (por ejemplo, respaldar en una carpeta compartida). |

### 19.5 Pantallas
- Conexión: progreso del descubrimiento y de la última IP conocida (16.4), con reintento automático.
- Emparejamiento: el código corto de comparación (16.3) en grande y un mensaje de espera de aprobación en la PC. Sin entrada de texto.
- Principal: barra de estado global de la nube (17.1) y lista de juegos con estados (17.2) en un `GuiOptionBrowser`. Botones: Sincronizar todo y Actualizar.
- Progreso y resumen: barra de avance por juego, botón Cancelar y resumen final (16.5).
- Conflicto: dos tarjetas lado a lado (Wii frente a PC/nube) con los botones de 16.6.
- Actualización de la app: aviso y confirmación con un botón (16.8).
- Ajustes (solo lectura): modo de sincronización, consola emparejada, versión de la app y de la PC.
- Selector de IP (último recurso): dígitos con `GuiButton` y la cruceta, sin teclado.

### 19.6 Reglas de diseño
- Todas las posiciones y tamaños se expresan en el lienzo fijo de 640×480; la biblioteca lo adapta a la salida de vídeo.
- Cada estado se muestra con icono, color y texto, con las mismas etiquetas que la interfaz de la PC.
- Todas las acciones deben poder hacerse con el puntero y también solo con la cruceta y el foco, para que funcionen con Classic Controller y mando de GameCube.
- Máximo tres acciones por pantalla.
- La interfaz nunca se bloquea: red, hashing e ISFS corren en hilos de trabajo, y la interfaz lee instantáneas del estado protegidas con `Mutex`.
- Memoria: iconos pequeños, carátulas solo bajo demanda y con límite de caché (recomendación a validar midiendo en consola real).
- Seguridad de escritura: durante una escritura en la NAND no se permite salir. Si llega `ShutdownRequested` o `ResetRequested`, se termina o se revierte el archivo en curso usando el respaldo, se detienen los hilos con `Thread::JoinAll()` y solo entonces se llama a `requestExit()`.
- Todos los textos pasan por la tabla de cadenas (UTF-8); sin textos fijos en el código.
- La vibración solo se usa en conflictos y errores y es configurable.

### 19.7 Pruebas
- Compilar con `make -f Makefile.wii` y usar las compilaciones automáticas (GitHub Actions) como referencia de la cadena de herramientas.
- La interfaz se puede revisar cargando el `.dol` en Dolphin; el acceso a ISFS, la red local y el rumble deben validarse en una consola real.
- Usar el registro por UDP hacia la PC para depurar sin necesidad de pantalla adicional.

### 19.8 Cambios en los hitos y preguntas abiertas
- La consola de texto prevista en los hitos 2 a 4 se sustituye por pantallas de libgui, y el punto «GUI» del hito 5 se adelanta.
- Hito 11: esqueleto de la app con libgui (plantilla de `demo.cpp`, lienzo, pantalla principal con datos de prueba y sin red).
- Hito 12: conectar las pantallas al protocolo y a los estados de las secciones 15 a 17, incluida la pantalla de conflictos.
- ¿Qué versión exacta de GPL declara libgui y es compatible con el código de Savegame Manager GX que se pudiera reutilizar?
- ¿Qué recursos gráficos y sonoros propios se usarán en lugar de los de la plantilla?
- ¿Se aprovechará más adelante la compatibilidad con el GamePad de Wii U (vía libwiidrc) o con SMB?

## 20. Nombre de la aplicación: SyncSaveManager

El nombre definitivo de la aplicación es SyncSaveManager. Se eligió para no usar la palabra «Wii», marca de Nintendo, en el nombre del producto. Los nombres anteriores (WiiSync y WiiSyncSaves) quedan descartados y no deben aparecer en el código, los paquetes ni los textos.

### 20.1 Nombres de producto y componentes

| Elemento | Nombre | Dónde se usa |
|---|---|---|
| Producto | `SyncSaveManager` | Títulos de ventana, textos de las dos interfaces, README y logs |
| Aplicación de PC (Rust) | `syncsavemanager-desktop` | Paquete, repositorio y ejecutable |
| Aplicación de Wii (homebrew) | `syncsavemanager-wii` | Proyecto de devkitPPC |
| Mensaje de descubrimiento UDP | `SYNCSAVEMANAGER_HELLO v1` | Sección 5.1 |
| Carpeta en la SD | `apps/syncsavemanager/` | `boot.dol`, `meta.xml`, `icon.png`, archivo de estado y respaldos (secciones 6.2, 6.4 y 8) |
| Carpeta en Drive | `SyncSaveManager/` | Carpeta visible en el Drive del usuario (sección 15.2) |
| Servicio del almacén seguro | `SyncSaveManager` | Nombre bajo el que se guardan el token de Google y los secretos de emparejamiento (secciones 15.3 y 16.3) |

### 20.2 Cómo aparece en la Wii
- En Homebrew Channel, el campo de nombre del `meta.xml` será `SyncSaveManager`, con una descripción corta tipo «Sincroniza tus partidas entre tu consola, Dolphin y la nube». Conviene revisar en la documentación de Homebrew Channel los límites de longitud de cada campo.
- La pantalla principal de la app (sección 19.5) y la de ajustes muestran el nombre y la versión.
- La carpeta de la SD es `apps/syncsavemanager/`.

### 20.3 Cómo aparece en la PC y en la nube
- La aplicación de escritorio, su icono de bandeja y la ventana usan el nombre `SyncSaveManager`.
- En Drive la carpeta visible se llama `SyncSaveManager`.
- El nombre de la pantalla de consentimiento de Google (OAuth) debe ser también `SyncSaveManager`.

### 20.4 Marcas y nombres parecidos
- El nombre ya no incluye «Wii», pero la documentación sigue nombrando la consola, Dolphin y Homebrew Channel de forma descriptiva. Conviene indicar en el README y en las pantallas de «Acerca de» que SyncSaveManager es un proyecto no oficial, no afiliado a Nintendo ni al equipo de Dolphin, y no usar logotipos ni recursos gráficos de Nintendo.
- Existe una aplicación homebrew con nombre muy parecido (Savegame Manager GX, sección 4). Se recomienda aclarar en el README que son proyectos distintos y comprobar, antes de publicar, que el nombre no choque con otra app en los catálogos de homebrew.
