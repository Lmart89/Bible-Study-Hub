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

Radio por internet (como en el plugin K3 Audio Player): la GStreamer del K3 no tiene fuente HTTP, así
que el curl del propio Kindle descarga el stream en una FIFO (<carpeta>/radio) y gst-launch, en un
proceso hijo, la reproduce:
    gst-launch fdsrc fd=0 ! queue ! mfw_aacdecoder (o mfw_mp3decoder) ! … ! alsasink < FIFO
En un proceso hijo porque el decodificador AAC del K3 se cae de vez en cuando con streams HE-AAC (BBN,
cada ~40-90 s: «failed to allocate 4294967xxx bytes»); el motor sigue vivo y lo vuelve a lanzar en
1 s. El curl del K3 (OpenSSL 0.9.8) no abre HTTPS moderno: las emisoras van con http://. Si se corta
la conexión, decodificador y conexión vuelven a empezar juntos, esperando cada vez un poco más; «pausa»
corta el stream y «sigue» vuelve a conectar (es en vivo: sigue en el presente). El volumen de la radio
es el del sistema (control «Playback» del K3): cambia sin cortes y se devuelve al parar la radio.

Órdenes (una por línea en la FIFO <carpeta>/ordenes):
    play <ruta> | desde <seg> <ruta> | radio <aac|mp3> <url> | pausa | sigue | alterna | detener
    ir <seg> | mover <±seg> | vol <0-150> | marca <id> | estado | salir
Estado en <carpeta>/estado (clave=valor; cada segundo y tras cada orden):
    estado=detenido|reproduciendo|pausa|conectando|fin|error, archivo, pos, dur, vol, error, tipo, kbps, n, pid
    (con la radio: tipo=radio, archivo=<url>, pos = segundos escuchados)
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
local RUTA_RADIO = dir .. "/radio"
local RUTA_DAC = dir .. "/dac_base"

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

---------------------------------------------------------------- radio
-- radio: { codec, url, curl = pid, dec = pid, fifo_fd, intentos, reintentar_en, dec_en, empezo, curl_ok }
local radio = nil
local RADIO_MAX_INTENTOS = 12

local function vivo(pid) return pid ~= nil and C.kill(pid, 0) == 0 end

--- Termina un proceso hijo y espera (hasta 1 s) a que no esté: un decodificador nuevo necesita el
-- dispositivo de audio libre.
local function terminarHijo(pid)
    if not vivo(pid) then return end
    C.kill(pid, 15)
    for _ = 1, 20 do
        if not vivo(pid) then return end
        C.poll(nil, 0, 50)
    end
    C.kill(pid, 9)
end

--- Lanza una orden de la shell en segundo plano y devuelve su pid.
local function lanzar(cmd)
    local p = io.popen(cmd .. " & echo $!")
    local pid = p and tonumber(p:read("*l") or "")
    if p then p:close() end
    return pid
end

--- curl escribe el stream en la FIFO. Si deja de recibir (menos de 1 KB/s durante 20 s: servidor
-- colgado) se cierra, y el latido empieza otra vez.
local function lanzarCurl()
    local url = radio.url:gsub("'", "")
    radio.curl = lanzar(string.format("curl -s -L -N --connect-timeout 15 --speed-limit 1000 --speed-time 20 "
        .. "-A BSH-K3 '%s' > '%s' 2>/dev/null", url, RUTA_RADIO))
    return radio.curl
end

--- gst-launch lee la FIFO (su entrada estándar) con el decodificador del K3, a volumen completo.
local function lanzarDecodificador()
    local dec = radio.codec == "mp3" and "mfw_mp3decoder" or "mfw_aacdecoder"
    radio.dec = lanzar(string.format("gst-launch fdsrc fd=0 ! queue ! %s ! audioconvert ! audioresample ! "
        .. "alsasink < '%s' > /dev/null 2>&1", dec, RUTA_RADIO))
    radio.dec_en = ms()
    return radio.dec
end

-- Volumen de la radio: gst-launch no cambia su volumen mientras suena, así que la radio usa el volumen
-- digital del convertidor del K3 («Playback», WM8960: 0-255, 0,5 dB por paso). El valor que tiene al
-- empezar la radio es el 100 %; cada porcentaje da la misma ganancia en dB que el volumen de la música
-- local (20·log10(vol/100)). Al parar la radio se devuelve el valor original, que se guarda en un
-- archivo por si el motor terminara de golpe (el siguiente arranque lo devuelve).
local DAC = "Playback"
local dac_base, dac_ahora = nil, nil

local function dacLeer()
    local p = io.popen("amixer sget '" .. DAC .. "' 2>/dev/null")
    local s = p and p:read("*a") or ""
    if p then p:close() end
    return tonumber(s:match("Front Left: (%d+)") or s:match("Mono: (%d+)") or "")
end

local function dacPoner(v)
    os.execute(string.format("amixer -q sset '%s' %d 2>/dev/null", DAC, v))
    dac_ahora = v
end

local function volumenRadio()
    if not dac_base then
        local f = io.open(RUTA_DAC, "r")
        if f then dac_base = tonumber(f:read("*l") or ""); f:close() end
        if not dac_base then
            dac_base = dacLeer()
            if not dac_base then return end
            f = io.open(RUTA_DAC, "w")
            if f then f:write(dac_base, "\n"); f:close() end
        end
    end
    local v = 0
    if E.vol > 0 then v = math.floor(dac_base + 2 * 20 * math.log10(E.vol / 100) + 0.5) end
    v = math.max(0, math.min(255, v))
    if v ~= dac_ahora then dacPoner(v) end
end

local function devolverDac()
    if not dac_base then return end
    dacPoner(dac_base)
    os.remove(RUTA_DAC)
    dac_base, dac_ahora = nil, nil
end

--- Vacía la FIFO (el motor la tiene abierta también para leer, sin bloquear).
local function vaciarFifo()
    if not radio.fifo_fd then return end
    local b = ffi.new("char[4096]")
    while C.read(radio.fifo_fd, b, 4096) > 0 do end
end

--- Decodificador nuevo Y conexión nueva, con la FIFO vaciada entre medio: el decodificador AAC del K3
-- no se resincroniza si empieza a mitad de una trama («Internal data flow error»), y una conexión
-- HTTP nueva siempre empieza al principio de una.
local function reiniciarStream(motivo)
    log("radio: " .. motivo .. "; decodificador y conexión de nuevo")
    terminarHijo(radio.curl)
    terminarHijo(radio.dec)
    radio.curl, radio.dec = nil, nil
    vaciarFifo()
    lanzarDecodificador()
    lanzarCurl()
    E.estado = "conectando"
end

local function pararRadio()
    if not radio then return end
    terminarHijo(radio.curl)
    terminarHijo(radio.dec)
    radio.curl, radio.dec = nil, nil
    devolverDac()
    if radio.fifo_fd then
        C.close(radio.fifo_fd)
        radio.fifo_fd = nil
    end
end

--- La FIFO, el decodificador y el primer curl. El motor tiene la FIFO abierta para leer y escribir:
-- ningún lado la ve cerrada nunca.
local function crearRadio()
    pararRadio()
    destruir()
    os.remove(RUTA_RADIO)
    C.mkfifo(RUTA_RADIO, tonumber("600", 8))
    local fd = C.open(RUTA_RADIO, 2 + O_NONBLOCK) -- O_RDWR
    if fd < 0 then return false, "no se pudo abrir la FIFO de la radio" end
    radio.fifo_fd = fd
    if not lanzarDecodificador() then return false, "no se pudo lanzar gst-launch" end
    if not lanzarCurl() then return false, "no se pudo lanzar curl" end
    E.tipo, E.archivo, E.dur, E.pos, E.error, E.kbps = "radio", radio.url, 0, 0, "", 0
    E.estado = "conectando"
    radio.empezo = nil
    radio.reintentar_en = nil
    volumenRadio()
    log("radio: conectando con", radio.url, "(" .. radio.codec .. ", curl " .. radio.curl .. ", decodificador " .. radio.dec .. ")")
    return true
end

--- Nada funciona (o falla una y otra vez): se para todo y se dice.
local function rendirseRadio(motivo)
    pararRadio()
    E.estado, E.error = "error", "sin conexión con la emisora (" .. tostring(motivo) .. ")"
    log("radio: se abandona:", motivo)
end

local function empezarRadio(codec, url)
    pararRadio()
    destruir()
    radio = { codec = codec, url = url, intentos = 0 }
    local ok, motivo = crearRadio()
    if not ok then rendirseRadio(motivo) end
end

--- Una vez por segundo con una emisora puesta. Cualquier corte (curl terminó: red caída, servidor que
-- cierra o se cuelga; o el decodificador terminó: fallo, audio ocupado) vuelve a empezar
-- decodificador y conexión juntos, tras 1, 2, 4… hasta 30 s; si el decodificador cayó con la conexión
-- funcionando (HE-AAC), en 1 s. 60 s sonando bien ponen la cuenta a cero.
local function latidoRadio()
    local ahora = ms()
    local corte = nil
    if radio.curl and not vivo(radio.curl) then corte = "conexión cerrada"
    elseif radio.dec and not vivo(radio.dec) then corte = "el decodificador se detuvo" end
    if corte then
        local cayo = radio.dec == nil or not vivo(radio.dec)
        terminarHijo(radio.curl)
        terminarHijo(radio.dec)
        radio.curl, radio.dec = nil, nil
        local espera
        if cayo and radio.curl_ok then
            espera = 1
        else
            radio.intentos = radio.intentos + 1
            if radio.intentos > RADIO_MAX_INTENTOS then return rendirseRadio(corte .. ", una y otra vez") end
            espera = math.min(30, 2 ^ (radio.intentos - 1))
        end
        radio.curl_ok = nil
        radio.reintentar_en = ahora + espera * 1000
        E.estado = "conectando"
        log(string.format("radio: %s; de nuevo en %d s (intento %d)", corte, espera, radio.intentos))
    elseif not radio.dec and radio.reintentar_en and ahora >= radio.reintentar_en then
        radio.reintentar_en = nil
        reiniciarStream("reconectando")
    end
    -- suena cuando el decodificador lleva 3 s con curl conectado; el tiempo escuchado cuenta desde ahí
    -- (y sigue contando tras las reconexiones)
    if E.estado == "conectando" and radio.curl and radio.dec and ahora - radio.dec_en >= 3000 then
        radio.curl_ok = true
        E.estado = "reproduciendo"
        radio.empezo = radio.empezo or ahora
        log("radio: sonando")
    end
    if radio.empezo then E.pos = (ahora - radio.empezo) / 1000 end
    if radio.intentos > 0 and E.estado == "reproduciendo" and ahora - radio.dec_en > 60000 then radio.intentos = 0 end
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
    pararRadio()
    radio = nil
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
    if radio then return end -- en vivo: no hay dónde saltar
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
    elseif orden == "radio" then
        local codec, url = resto:match("^(%S+)%s+(%S+)$")
        if url then empezarRadio(codec, url) else log("radio: se esperaba <aac|mp3> <url>") end
    elseif orden == "pausa" and radio then
        -- en vivo: la pausa corta el stream (y suelta el audio); «sigue» vuelve a conectar
        if E.estado == "reproduciendo" or E.estado == "conectando" then
            pararRadio()
            radio.reintentar_en = nil
            E.estado = "pausa"
        end
    elseif orden == "sigue" and radio then
        if E.estado == "pausa" or E.estado == "error" then
            radio.intentos = 0
            local ok, motivo = crearRadio()
            if not ok then rendirseRadio(motivo) end
        end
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
        pararRadio()
        radio = nil
        destruir()
        E.estado, E.pos = "detenido", 0
    elseif orden == "ir" then
        ir(tonumber(resto) or 0)
    elseif orden == "mover" then
        ir(E.pos + (tonumber(resto) or 0))
    elseif orden == "vol" then
        E.vol = math.max(0, math.min(150, tonumber(resto) or 100))
        aplicarVolumen()
        if radio and radio.fifo_fd then volumenRadio() end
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

-- el motor terminó de golpe con la radio puesta la vez anterior: se devuelve el volumen del sistema
do
    local f = io.open(RUTA_DAC, "r")
    if f then
        dac_base = tonumber(f:read("*l") or "")
        f:close()
        if dac_base then
            log("se devuelve el volumen del sistema que dejó la vez anterior:", dac_base)
            devolverDac()
        else
            os.remove(RUTA_DAC)
        end
    end
end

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
        if radio then
            if E.estado == "conectando" or E.estado == "reproduciendo" then latidoRadio() end
        elseif E.estado == "reproduciendo" then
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

pararRadio()
destruir()
os.remove(RUTA_RADIO)
C.close(fd)
if fd_w >= 0 then C.close(fd_w) end
E.estado = "cerrado"
escribirEstado()
log("motor cerrado")
