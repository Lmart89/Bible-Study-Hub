--[[--
BSH - K3: motor de música. Proceso aparte (no es un módulo de la app): lo lanza bsh_k3_musica con
el luajit de KOReader, desde la carpeta de la app:

    ./luajit app/bsh_k3_musica_motor.lua <carpeta> <pid de KOReader>

Reproduce con la GStreamer 0.10 del Kindle por LuaJIT FFI. MP3: tubería propia
    fdsrc fd=N ! mfw_mp3decoder ! audioconvert ! audioresample ! volume ! alsasink
Para saltar no usa el seek de GStreamer (en el K3 tarda 7-9 s hacia adelante y bloquea): cierra la
tubería y abre otra que lee el archivo desde el byte que corresponde al segundo pedido
(bsh_k3_mp3: duración y bytes por segundo). Otros formatos: playbin con su seek. Probado en el K3
(rondas 4-6 del sondeo de audio): saltos de 120-170 ms, VBR y 320 kbps.

Órdenes (una por línea en la FIFO <carpeta>/ordenes):
    play <ruta> | desde <seg> <ruta> | pausa | sigue | alterna | detener
    ir <seg> | mover <±seg> | vol <0-150> | marca <id> | estado | salir
Estado en <carpeta>/estado (clave=valor; cada segundo y tras cada orden):
    estado=detenido|reproduciendo|pausa|fin|error, archivo, pos, dur, vol, error, tipo, kbps, n, pid
Si KOReader deja de existir (cierre o fallo), el motor se cierra solo.
--]]--

local ffi = require("ffi")
local bit = require("bit")

-- los módulos de la app (bsh_k3_mp3) están junto a este archivo
local carpeta_app = (arg[0] or ""):match("^(.*)/[^/]*$") or "."
package.path = carpeta_app .. "/?.lua;" .. package.path
local Mp3 = require("bsh_k3_mp3")

ffi.cdef[[
typedef int gboolean;
typedef long long gint64;
typedef unsigned long long guint64;
typedef struct { unsigned int domain; int code; char *message; } GError;

void gst_init(int *argc, char ***argv);
void *gst_element_factory_make(const char *factory, const char *name);
void *gst_parse_launch(const char *pipeline_description, GError **error);
void *gst_bin_get_by_name(void *bin, const char *name);
int gst_element_set_state(void *element, int state);
int gst_element_get_state(void *element, int *state, int *pending, guint64 timeout);
gboolean gst_element_query_position(void *element, int *format, gint64 *cur);
gboolean gst_element_query_duration(void *element, int *format, gint64 *dur);
gboolean gst_element_seek_simple(void *element, int format, int flags, gint64 pos);
void *gst_pipeline_get_bus(void *pipeline);
void *gst_bus_pop(void *bus);
void *gst_bus_pop_filtered(void *bus, int types);
const void *gst_message_get_structure(void *message);
void gst_message_parse_error(void *message, GError **gerror, char **debug);
void gst_mini_object_unref(void *mini_object);
void gst_object_unref(void *object);

void g_object_set(void *object, const char *first_property_name, ...);
char *g_filename_to_uri(const char *filename, const char *hostname, GError **error);
void g_free(void *mem);
void g_error_free(GError *error);

struct pollfd { int fd; short events; short revents; };
int poll(struct pollfd *fds, unsigned long nfds, int timeout);
int open(const char *pathname, int flags, ...);
long read(int fd, void *buf, unsigned long count);
long lseek(int fd, long offset, int whence);
int close(int fd);
int mkfifo(const char *pathname, unsigned int mode);
int getpid(void);
int kill(int pid, int sig);
int setpriority(int which, int who, int prio);
struct bsh_timespec { long tv_sec; long tv_nsec; };
int clock_gettime(int clk_id, struct bsh_timespec *tp);
]]

local C = ffi.C

-- Prioridad un poco más alta que BSH (nice -5) ANTES de crear los hilos de GStreamer, que la
-- heredan. Decodificar casi no gasta CPU; si espera a BSH (abrir un comentario la ocupa ~6 s), el
-- sonido se corta y las órdenes de pausa se quedan esperando (1.14/1.15 con nice 10: hasta 7 s).
-- La lentitud de 1.13 no era el audio, era el pintado en Lua del K3 (ver bsh_k3_reproductor).
local PRIORIDAD = -5
if C.setpriority(0, 0, PRIORIDAD) ~= 0 then PRIORIDAD = 0 end

local gst = ffi.load("libgstreamer-0.10.so.0")
local gobject = ffi.load("libgobject-2.0.so.0")
local glib = ffi.load("libglib-2.0.so.0")

local ST_NULL, ST_PAUSED, ST_PLAYING = 1, 3, 4
local FMT_TIME = 3
local SEEK_FLUSH, SEEK_KEY_UNIT = 1, 4
local MSG_EOS, MSG_ERROR = 1, 2
local SEG = 1000000000
local NULLP = ffi.cast("void *", nil)
local O_RDONLY, O_WRONLY, O_NONBLOCK = 0, 1, 2048
local POLLIN = 1

local dir = arg[1] or "/tmp/bsh_musica"
local pid_padre = tonumber(arg[2] or "")
os.execute("mkdir -p '" .. dir .. "'")
local RUTA_FIFO = dir .. "/ordenes"
local RUTA_ESTADO = dir .. "/estado"

local function log(...)
    io.stdout:write(os.date("%H:%M:%S "), table.concat({...}, " "), "\n")
    io.stdout:flush()
end

-- reloj monótono en ms (clock_gettime puede estar en librt en glibc 2.5)
local ts = ffi.new("struct bsh_timespec")
local reloj = C
if not pcall(function() return C.clock_gettime end) then
    local ok, rt = pcall(ffi.load, "librt.so.1")
    reloj = ok and rt or nil
end
local function ms()
    if reloj and reloj.clock_gettime(1, ts) == 0 then
        return tonumber(ts.tv_sec) * 1000 + math.floor(tonumber(ts.tv_nsec) / 1000000)
    end
    return os.time() * 1000
end

local function leer(ruta)
    local f = io.open(ruta, "r")
    if not f then return "" end
    local s = f:read("*a") or ""
    f:close()
    return s
end

--- Diagnóstico (cada 60 s en el registro): carga, memoria libre, memoria del motor y de KOReader.
local function diagnostico(estado, pid_koreader)
    local carga = leer("/proc/loadavg"):match("^(%S+ %S+ %S+)") or "?"
    local mem = leer("/proc/meminfo")
    local function kb(clave) return tonumber(mem:match(clave .. ":%s+(%d+)")) or 0 end
    local libre = kb("MemFree") + kb("Buffers") + kb("Cached")
    local yo = leer("/proc/self/status")
    local ko = pid_koreader and leer("/proc/" .. pid_koreader .. "/status") or ""
    log(string.format("diag: %s carga %s · libre %d MB (MemFree %d MB) · motor %s MB, %s hilos · KOReader %s MB",
        estado, carga, math.floor(libre / 1024), math.floor(kb("MemFree") / 1024),
        tostring(math.floor((tonumber(yo:match("VmRSS:%s+(%d+)")) or 0) / 1024)), yo:match("Threads:%s+(%d+)") or "?",
        tostring(math.floor((tonumber(ko:match("VmRSS:%s+(%d+)")) or 0) / 1024))))
end

---------------------------------------------------------------- estado
local E = {
    estado = "detenido", archivo = "", pos = 0, dur = 0, vol = 100,
    error = "", tipo = "", kbps = 0, n = 0, pid = C.getpid(), marca = "",
}
-- marca: la pone la app antes de cada canción («marca <id>»), para saber de qué orden es el estado
local CLAVES = { "estado", "archivo", "pos", "dur", "vol", "error", "tipo", "kbps", "n", "pid", "marca" }

local function escribirEstado()
    E.n = E.n + 1
    local tmp = RUTA_ESTADO .. ".tmp"
    local f = io.open(tmp, "w")
    if not f then return end
    for _, k in ipairs(CLAVES) do
        local v = E[k]
        if k == "pos" or k == "dur" then v = string.format("%.1f", v) end
        f:write(k, "=", tostring(v), "\n")
    end
    f:close()
    os.rename(tmp, RUTA_ESTADO)
end

---------------------------------------------------------------- GStreamer
gst.gst_init(nil, nil)
local tiene_filtrado = pcall(function() return gst.gst_bus_pop_filtered end)
log("motor iniciado, pid", E.pid, "padre", tostring(pid_padre), "nice", PRIORIDAD)
diagnostico("inicio", pid_padre)

local P = nil      -- tubería actual { el, bus, vol, fd, base }
local info = nil   -- cabecera del MP3 actual
local atasco, pos_anterior = 0, -1 -- segundos seguidos sin avanzar la posición (sonando)

local fmt = ffi.new("int[1]")
local val = ffi.new("gint64[1]")

local function destruir()
    if not P then return end
    gst.gst_element_set_state(P.el, ST_NULL)
    if P.vol ~= nil then gst.gst_object_unref(P.vol) end
    if P.bus ~= nil then gst.gst_object_unref(P.bus) end
    gst.gst_object_unref(P.el)
    if P.fd then C.close(P.fd) end
    P = nil
end

local function aplicarVolumen()
    if not P then return end
    local destino = P.vol ~= nil and P.vol or P.el
    gobject.g_object_set(destino, "volume", ffi.cast("double", E.vol / 100), NULLP)
end

local function crearMp3(desde, estado_gst)
    local desp = info.inicio + math.floor(math.max(0, desde) * info.bps)
    local fd = C.open(E.archivo, O_RDONLY)
    if fd < 0 then return false, "no se pudo abrir el archivo" end
    if C.lseek(fd, desp, 0) < 0 then
        C.close(fd)
        return false, "no se pudo posicionar en el byte " .. desp
    end
    local err = ffi.new("GError *[1]")
    local el = gst.gst_parse_launch(string.format(
        "fdsrc fd=%d ! mfw_mp3decoder ! audioconvert ! audioresample ! volume name=bshvol ! alsasink", fd), err)
    if el == nil then
        local texto = err[0] ~= nil and ffi.string(err[0].message) or "gst_parse_launch falló"
        if err[0] ~= nil then glib.g_error_free(err[0]) end
        C.close(fd)
        return false, texto
    end
    P = { el = el, bus = gst.gst_pipeline_get_bus(el), vol = gst.gst_bin_get_by_name(el, "bshvol"),
          fd = fd, base = desde }
    aplicarVolumen()
    if gst.gst_element_set_state(el, estado_gst) == 0 then
        destruir()
        return false, "no se pudo iniciar la reproducción"
    end
    return true
end

local function crearPlaybin(estado_gst)
    local el = gst.gst_element_factory_make("playbin", nil)
    if el == nil then return false, "no se pudo crear playbin" end
    local sink = gst.gst_element_factory_make("alsasink", nil)
    local vsink = gst.gst_element_factory_make("fakesink", nil)
    if sink ~= nil then gobject.g_object_set(el, "audio-sink", sink, NULLP) end
    if vsink ~= nil then gobject.g_object_set(el, "video-sink", vsink, NULLP) end
    local uri = glib.g_filename_to_uri(E.archivo, nil, nil)
    if uri == nil then
        gst.gst_object_unref(el)
        return false, "ruta inválida"
    end
    gobject.g_object_set(el, "uri", uri, NULLP)
    glib.g_free(uri)
    P = { el = el, bus = gst.gst_pipeline_get_bus(el), vol = nil, base = 0 }
    aplicarVolumen()
    if gst.gst_element_set_state(el, estado_gst) == 0 then
        destruir()
        return false, "no se pudo reproducir"
    end
    return true
end

local function consultar()
    if not P then return end
    fmt[0] = FMT_TIME
    if gst.gst_element_query_position(P.el, fmt, val) ~= 0 then
        E.pos = P.base + tonumber(val[0]) / SEG
    end
    if E.tipo == "playbin" then
        fmt[0] = FMT_TIME
        if gst.gst_element_query_duration(P.el, fmt, val) ~= 0 then
            E.dur = tonumber(val[0]) / SEG
        end
    end
end

local function fallar(texto)
    destruir()
    E.estado, E.error = "error", texto
    log(string.format("error: %s (en %s, %.1f s)", texto, E.archivo, E.pos))
end

local function cargar(ruta, desde)
    destruir()
    E.archivo, E.pos, E.dur, E.error, E.kbps = ruta, 0, 0, "", 0
    atasco, pos_anterior = 0, -1
    local f = io.open(ruta, "rb")
    if not f then return fallar("no existe: " .. ruta) end
    f:close()
    desde = desde or 0
    local ok, motivo
    info = nil
    if ruta:lower():match("%.mp3$") then
        info, motivo = Mp3.analizar(ruta)
        if info then
            E.tipo, E.dur, E.kbps = "mp3", info.dur, info.kbps
            desde = math.min(desde, math.max(0, info.dur - 1))
            log(string.format("mp3: inicio %d, %.1f s, %d kbps%s", info.inicio, info.dur, info.kbps,
                info.vbr and " VBR" or ""))
            ok, motivo = crearMp3(desde, ST_PLAYING)
        else
            log("cabecera MP3 no reconocida (" .. tostring(motivo) .. "), se usa playbin")
        end
    end
    if not info then
        E.tipo = "playbin"
        ok, motivo = crearPlaybin(desde > 0 and ST_PAUSED or ST_PLAYING)
        if ok and desde > 0 then
            local st = ffi.new("int[2]")
            gst.gst_element_get_state(P.el, st, st + 1, ffi.cast("guint64", 5 * SEG))
            gst.gst_element_seek_simple(P.el, FMT_TIME, SEEK_FLUSH + SEEK_KEY_UNIT, ffi.cast("gint64", desde * SEG))
            gst.gst_element_set_state(P.el, ST_PLAYING)
        end
    end
    if not ok then return fallar(motivo) end
    E.estado, E.pos = "reproduciendo", desde
    log(string.format("play %s desde %.1f (%s)", ruta, desde, E.tipo))
end

local function ir(seg)
    if E.estado ~= "reproduciendo" and E.estado ~= "pausa" then return end
    if E.dur > 0 then seg = math.min(seg, E.dur - 1) end
    seg = math.max(0, seg)
    if E.tipo == "mp3" and E.estado == "pausa" then
        E.pos = seg -- en pausa no hay tubería: «sigue» empieza ahí
        return
    end
    if not P then return end
    atasco, pos_anterior = 0, -1
    if E.tipo == "mp3" then
        destruir()
        local ok, motivo = crearMp3(seg, E.estado == "pausa" and ST_PAUSED or ST_PLAYING)
        if not ok then return fallar(motivo) end
    else
        gst.gst_element_seek_simple(P.el, FMT_TIME, SEEK_FLUSH + SEEK_KEY_UNIT, ffi.cast("gint64", seg * SEG))
    end
    E.pos = seg
end

---------------------------------------------------------------- bus
local function revisarBus()
    while P do
        local msg
        if tiene_filtrado then
            msg = gst.gst_bus_pop_filtered(P.bus, MSG_EOS + MSG_ERROR)
        else
            msg = gst.gst_bus_pop(P.bus) -- sin filtro se descartan; el fin se deduce por la posición
        end
        if msg == nil then return end
        if tiene_filtrado then
            if gst.gst_message_get_structure(msg) == nil then -- EOS no tiene estructura
                gst.gst_mini_object_unref(msg)
                destruir()
                E.estado, E.pos = "fin", E.dur
                return
            end
            local err = ffi.new("GError *[1]")
            local dbg = ffi.new("char *[1]")
            gst.gst_message_parse_error(msg, err, dbg)
            local texto = err[0] ~= nil and ffi.string(err[0].message) or "error desconocido"
            if dbg[0] ~= nil then log("detalle:", ffi.string(dbg[0])); glib.g_free(dbg[0]) end
            if err[0] ~= nil then glib.g_error_free(err[0]) end
            gst.gst_mini_object_unref(msg)
            return fallar(texto)
        end
        gst.gst_mini_object_unref(msg)
    end
end

---------------------------------------------------------------- órdenes
local corriendo = true

local function ejecutar(linea)
    local orden, resto = linea:match("^%s*(%S+)%s*(.-)%s*$")
    if not orden then return end
    log("orden:", linea)
    if orden == "play" then
        cargar(resto)
    elseif orden == "desde" then
        local s, ruta = resto:match("^(%S+)%s+(.+)$")
        cargar(ruta or "", tonumber(s))
    elseif orden == "pausa" then
        if P and E.estado == "reproduciendo" then
            consultar()
            if E.tipo == "mp3" then
                -- MP3: la pausa cierra la tubería (y suelta el audio); «sigue» la abre en la misma
                -- posición, como un salto (~150 ms). Pasar a PAUSED podía quedarse esperando segundos.
                destruir()
            else
                gst.gst_element_set_state(P.el, ST_PAUSED)
            end
            E.estado = "pausa"
        end
    elseif orden == "sigue" then
        if E.estado == "pausa" then
            if E.tipo == "mp3" and not P and info then
                local ok, motivo = crearMp3(E.pos, ST_PLAYING)
                if not ok then fallar(motivo) else E.estado = "reproduciendo" end
            elseif P then
                gst.gst_element_set_state(P.el, ST_PLAYING)
                E.estado = "reproduciendo"
            end
            atasco, pos_anterior = 0, -1
        end
    elseif orden == "alterna" then
        return ejecutar(E.estado == "pausa" and "sigue" or "pausa")
    elseif orden == "detener" then
        destruir()
        E.estado, E.pos = "detenido", 0
    elseif orden == "ir" then
        ir(tonumber(resto) or 0)
    elseif orden == "mover" then
        ir(E.pos + (tonumber(resto) or 0))
    elseif orden == "vol" then
        E.vol = math.max(0, math.min(150, tonumber(resto) or 100))
        aplicarVolumen()
    elseif orden == "marca" then
        E.marca = resto
    elseif orden == "salir" then
        corriendo = false
    elseif orden ~= "estado" then
        log("orden desconocida:", orden)
    end
    escribirEstado()
end

---------------------------------------------------------------- FIFO y bucle
C.mkfifo(RUTA_FIFO, tonumber("666", 8)) -- si ya existe, falla sin problema
local fd = C.open(RUTA_FIFO, O_RDONLY + O_NONBLOCK)
if fd < 0 then
    log("no se pudo abrir la FIFO", RUTA_FIFO)
    os.exit(1)
end
-- un escritor propio para que la FIFO no quede en EOF entre órdenes
local fd_w = C.open(RUTA_FIFO, O_WRONLY + O_NONBLOCK)

escribirEstado()
log("escuchando órdenes en", RUTA_FIFO)

local pfd = ffi.new("struct pollfd[1]")
local buf = ffi.new("char[512]")
local pendiente = ""
local ultimo = os.time()
local vuelta = ms()

while corriendo do
    -- el bucle espera 250 ms como mucho: si tarda mucho más, alguien se lleva la CPU
    local ahora_ms = ms()
    if ahora_ms - vuelta > 1500 then log(string.format("motor detenido %d ms", ahora_ms - vuelta)) end
    vuelta = ahora_ms
    pfd[0].fd, pfd[0].events, pfd[0].revents = fd, POLLIN, 0
    if C.poll(pfd, 1, 250) > 0 and bit.band(pfd[0].revents, POLLIN) ~= 0 then
        local n = C.read(fd, buf, 512)
        if n > 0 then
            pendiente = pendiente .. ffi.string(buf, n)
            for linea in pendiente:gmatch("([^\n]*)\n") do
                ejecutar(linea)
                if not corriendo then break end
            end
            pendiente = pendiente:match("[^\n]*$")
        end
    end
    revisarBus()
    local ahora = os.time()
    if ahora ~= ultimo then
        ultimo = ahora
        if E.estado == "reproduciendo" then
            consultar()
            if not tiene_filtrado and E.dur > 0 and E.pos >= E.dur - 0.5 then
                destruir()
                E.estado, E.pos = "fin", E.dur
            end
            -- sonando pero sin avanzar (el audio se quedó sin datos y GStreamer no se recupera):
            -- se vuelve a abrir en el mismo sitio
            if E.estado == "reproduciendo" and P then
                if E.pos <= pos_anterior + 0.05 then atasco = atasco + 1 else atasco = 0 end
                pos_anterior = E.pos
                if atasco >= 4 and E.tipo == "mp3" then
                    log(string.format("atascado en %.1f s: se vuelve a abrir ahí", E.pos))
                    atasco, pos_anterior = 0, -1
                    ir(E.pos)
                end
            end
        else
            atasco, pos_anterior = 0, -1
        end
        escribirEstado()
        if ahora % 60 == 0 then diagnostico(string.format("%s %.0f s", E.estado, E.pos), pid_padre) end
        -- KOReader ya no existe (cerrado o caído): no seguir sonando solos
        if pid_padre and ahora % 5 == 0 and C.kill(pid_padre, 0) ~= 0 then
            log("KOReader terminó: el motor se cierra")
            corriendo = false
        end
    end
end

destruir()
C.close(fd)
if fd_w >= 0 then C.close(fd_w) end
E.estado = "cerrado"
escribirEstado()
log("motor cerrado")
