--[[--
Descargas por HTTP/HTTPS con la pila de KOReader (socket.http + luasec, socketutil), como el plugin
de noticias. Para feeds y páginas de devocionales: solo GET, con límite de tiempo y tamaño.

    local texto, err = Http.obtener(url)       -- texto o nil y un mensaje para el usuario

La conexión a la red la pide quien llama (NetworkMgr:runWhenOnline).
--]]--

local logger = require("logger")

local Http = {}

Http.ESPERA = 15          -- segundos sin respuesta
Http.MAXIMO_TIEMPO = 60   -- segundos para toda la descarga
Http.MAXIMO_BYTES = 4 * 1024 * 1024

Http.MAXIMO_REDIRECCIONES = 5

--- La dirección de una redirección (Location), completa aunque venga relativa.
function Http.resolver(base, destino)
    destino = (destino or ""):gsub("^%s+", ""):gsub("%s+$", "")
    if destino:match("^https?://") then return destino end
    local origen = base:match("^(https?://[^/]+)")
    if destino:sub(1, 2) == "//" then return base:match("^(https?:)") .. destino end
    if destino:sub(1, 1) == "/" then return origen .. destino end
    return (base:match("^(.*/)") or (origen .. "/")) .. destino
end

--- GET url → contenido (texto), o nil y el error. Sigue las redirecciones (también de http a
-- https, que socket.http no sigue solo).
function Http.obtener(url, o)
    o = o or {}
    if type(url) ~= "string" or not url:match("^https?://") then return nil, "la dirección debe empezar con http:// o https://" end
    for _ = 1, Http.MAXIMO_REDIRECCIONES do
        local contenido, err, headers, destino = Http.pedir(url, o)
        if not destino then return contenido, err, headers end
        url = Http.resolver(url, destino)
    end
    return nil, "la página redirige demasiadas veces"
end

--- Un GET sin seguir redirecciones: contenido, err, headers, o nil, nil, headers, destino.
function Http.pedir(url, o)
    local http = require("socket.http")
    local ltn12 = require("ltn12")
    local socket = require("socket")
    local socketutil = require("socketutil")
    local partes = {}
    socketutil:set_timeout(o.espera or Http.ESPERA, o.maximo or Http.MAXIMO_TIEMPO)
    local ok, code, headers, status = pcall(function()
        return socket.skip(1, http.request{
            url = url,
            method = "GET",
            sink = socketutil.table_sink(partes),
            headers = { ["Accept"] = "application/rss+xml, application/atom+xml, application/xml, text/html;q=0.9, */*;q=0.5" },
            redirect = false,
        })
    end)
    socketutil:reset_timeout()
    if not ok then
        logger.warn("[BSH] http:", url, code)
        return nil, "no se pudo conectar"
    end
    local contenido = table.concat(partes)
    if code == socketutil.TIMEOUT_CODE or code == socketutil.SINK_TIMEOUT_CODE then
        return nil, "la página tardó demasiado en responder"
    end
    if code == socketutil.SSL_HANDSHAKE_CODE then return nil, "falló la conexión segura (HTTPS)" end
    if type(code) ~= "number" then
        logger.warn("[BSH] http:", url, status or code)
        return nil, "sin conexión a Internet"
    end
    if code >= 300 and code < 400 then
        local destino = headers and (headers.location or headers.Location)
        if destino and destino ~= "" then return nil, nil, headers, destino end
        return nil, "la página redirige sin decir a dónde"
    end
    if code >= 400 then return nil, "la página respondió con el error " .. code end
    if #contenido == 0 then return nil, "la página llegó vacía" end
    if #contenido > (o.maximo_bytes or Http.MAXIMO_BYTES) then return nil, "la página es demasiado grande" end
    return contenido, nil, headers
end

return Http
