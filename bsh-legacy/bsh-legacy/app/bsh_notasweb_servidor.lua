--[[--
Servidor del editor web de notas para los Kindle sin pantalla táctil (K3, K4, K5) con KOReader
legacy: el de BSH Text Editor 2 (bshtexteditor_servidor) solo con las rutas del editor web.

Usa el servidor TCP de KOReader (ui/message/simpletcpserver), que entrega las cabeceras; el cuerpo
se lee aquí. Para entrar se escribe el código de 4 cifras que muestra el Kindle y luego una cookie
lo recuerda. En el Kindle abre el puerto en su cortafuegos mientras está encendido.

    GET  /entrar?pin=1234      comprueba el código
    GET  /                     la página del editor web (bsh_notasweb_html, traducida)
    GET  /notas                lista de notas (JSON)
    POST /nueva                nota nueva sin guardar como nota activa
    GET  /nota?id=N            elige la nota activa y la devuelve (JSON)
    GET  /contenido            Markdown de la nota activa
    GET  /metadatos            subtítulo e interlineado de la nota activa (JSON)
    POST /guardar?subtitulo=&interlineado=   guarda el Markdown que llega en el cuerpo
    PUT  /importar?n=nombre    documento de Word (.docx): lo devuelve convertido (JSON)
    POST /cerrar               termina la sesión

Es independiente de bsh_servidor_web (actualizaciones de BSH-K3), para no tocar lo que ya funciona
en el Kindle real.
--]]--

local logger = require("logger")
local Textos = require("bsh_notasweb_textos")

local M = {}

M.PUERTOS = { 8080, 8081, 8082, 8090 } -- se usa el primero libre
local TROZO = 65536
local ESPERA = 10 -- segundos sin datos antes de dar por perdida una conexión
M.MAX_NOTA = 262144
M.MAX_DOCX = 20 * 1024 * 1024

local ESTADOS = { [200] = "OK", [302] = "Found", [400] = "Bad Request", [403] = "Forbidden",
    [404] = "Not Found", [411] = "Length Required", [500] = "Internal Server Error" }

--- Texto y direcciones ---------------------------------------------------------------

local function html(s)
    return (tostring(s):gsub("&", "&amp;"):gsub("<", "&lt;"):gsub(">", "&gt;"):gsub('"', "&quot;"))
end

function M.jsonTexto(s)
    local reemplazo = { ['\\'] = "\\\\", ['"'] = '\\"', ["\b"] = "\\b",
        ["\f"] = "\\f", ["\n"] = "\\n", ["\r"] = "\\r", ["\t"] = "\\t" }
    return '"' .. tostring(s or ""):gsub('[%z\1-\31\\"]', function(c)
        return reemplazo[c] or string.format("\\u%04x", c:byte())
    end) .. '"'
end
local jsonTexto = M.jsonTexto

--- %XX y + → texto.
function M.decodificar(s)
    return ((s or ""):gsub("%+", " "):gsub("%%(%x%x)", function(h) return string.char(tonumber(h, 16)) end))
end

local function consulta(q)
    local t = {}
    for par in (q or ""):gmatch("[^&]+") do
        local k, v = par:match("^([^=]*)=?(.*)$")
        t[M.decodificar(k)] = M.decodificar(v)
    end
    return t
end

--- Nombre de archivo que acepta FAT32, sin carpetas. nil si queda vacío.
function M.limpiarNombre(n)
    n = (n or ""):gsub("^.*[/\\]", ""):gsub("[%c]", ""):gsub('[:%*%?"<>|]', "_")
    n = n:gsub("^[%s%.]+", ""):gsub("[%s%.]+$", "")
    return n ~= "" and n or nil
end

--- Texto de las cabeceras → { metodo, ruta, consulta, cabeceras }, o nil.
function M.leerPeticion(texto)
    local metodo, destino = texto:match("^(%u+) (%S+) HTTP/")
    if not metodo then return nil end
    local ruta, q = destino:match("^([^?]*)%??(.*)$")
    local cab = {}
    for linea in texto:gmatch("[^\r\n]+") do
        local k, v = linea:match("^([%w%-]+):%s*(.-)%s*$")
        if k then cab[k:lower()] = v end
    end
    return { metodo = metodo, ruta = ruta, consulta = consulta(q), cabeceras = cab }
end

--- Servidor ----------------------------------------------------------------------------------

local Servidor = {}
Servidor.__index = Servidor

--- o: { editor_web (bsh_notasweb_notas.sesion), idioma = "es"|"en", marca = "nombre en la página",
-- temporal = carpeta para el .docx mientras se convierte (por defecto /tmp), al_evento = function(texto) }
function M.nuevo(o)
    local s = setmetatable({ editor_web = o.editor_web, idioma = o.idioma or "en", marca = o.marca,
        temporal = o.temporal, al_evento = o.al_evento }, Servidor)
    s.T = Textos.para(s.idioma)
    s.marca = s.marca or s.T.marca
    math.randomseed(os.time() + math.floor((os.clock() % 1) * 1e6))
    s.pin = string.format("%04d", math.random(0, 9999))
    local t = {}
    for i = 1, 16 do t[i] = string.format("%x", math.random(0, 15)) end
    s.clave = table.concat(t)
    return s
end

--- Envía todo, aunque el socket acepte solo una parte cada vez.
local function enviar(cliente, datos)
    local i = 1
    while i <= #datos do
        local ultimo, err, parcial = cliente:send(datos, i)
        ultimo = ultimo or parcial
        if not ultimo or ultimo < i then return nil, err end
        i = ultimo + 1
        if err and err ~= "timeout" then return nil, err end
    end
    return true
end

local function cabecera(codigo, extra)
    local t = { "HTTP/1.0 " .. codigo .. " " .. (ESTADOS[codigo] or "Error") }
    for _, l in ipairs(extra or {}) do t[#t + 1] = l end
    t[#t + 1] = "Connection: close"
    return table.concat(t, "\r\n") .. "\r\n\r\n"
end

function Servidor:responder(cliente, codigo, tipo, cuerpo, extra)
    cuerpo = cuerpo or ""
    local lineas = { "Content-Type: " .. tipo, string.format("Content-Length: %d", #cuerpo), "Cache-Control: no-store" }
    for _, l in ipairs(extra or {}) do lineas[#lineas + 1] = l end
    enviar(cliente, cabecera(codigo, lineas) .. cuerpo)
end

function Servidor:texto(cliente, codigo, t)
    self:responder(cliente, codigo, "text/plain; charset=utf-8", t)
end

function Servidor:json(cliente, t)
    self:responder(cliente, 200, "application/json; charset=utf-8", t)
end

function Servidor:avisar(texto)
    if self.al_evento then self.al_evento(texto) end
end

--- Atiende una petición. Siempre cierra la conexión.
function Servidor:atender(texto, cliente)
    cliente:settimeout(ESPERA)
    local ok, err = pcall(self._atender, self, texto, cliente)
    if not ok then
        logger.warn("[notasweb] servidor:", err)
        pcall(self.texto, self, cliente, 500, self.T.error_kindle)
    end
    cliente:close()
end

function Servidor:_atender(texto, cliente)
    local T, web = self.T, self.editor_web
    local p = M.leerPeticion(texto)
    if not p then return self:texto(cliente, 400, T.no_valida) end
    if p.ruta == "/entrar" then return self:entrar(cliente, p) end
    if not self:autorizado(p) then
        return self:responder(cliente, 403, "text/html; charset=utf-8", self:paginaEntrar())
    end
    if p.ruta == "/" and p.metodo == "GET" then
        return self:responder(cliente, 200, "text/html; charset=utf-8", self:pagina())
    end
    if p.ruta == "/notas" and p.metodo == "GET" then
        local filas = {}
        for _, n in ipairs(web.listar()) do
            filas[#filas + 1] = '{"id":' .. tostring(tonumber(n.id) or 0)
                .. ',"titulo":' .. jsonTexto(n.titulo)
                .. ',"extracto":' .. jsonTexto(n.extracto)
                .. ',"libro":' .. jsonTexto(n.referencia)
                .. ',"editada":' .. jsonTexto(n.editada_texto) .. '}'
        end
        return self:json(cliente, "[" .. table.concat(filas, ",") .. "]")
    end
    if p.ruta == "/nueva" and p.metodo == "POST" then
        local bien, e = web.nueva()
        if not bien then return self:texto(cliente, 500, tostring(e or T.no_creo)) end
        return self:texto(cliente, 200, "OK")
    end
    if p.ruta == "/nota" and p.metodo == "GET" then
        local bien, nota = web.seleccionar(tonumber(p.consulta.id))
        if not bien then return self:texto(cliente, 404, T.no_existe_nota) end
        local subtitulo, interlineado = web.metadatos()
        return self:json(cliente, '{"cuerpo":' .. jsonTexto(web.leer()) .. ',"subtitulo":' .. jsonTexto(subtitulo)
            .. ',"interlineado":' .. jsonTexto(interlineado) .. ',"titulo":' .. jsonTexto(nota.titulo) .. '}')
    end
    if p.ruta == "/contenido" and p.metodo == "GET" then
        return self:texto(cliente, 200, web.leer() or "")
    end
    if p.ruta == "/metadatos" and p.metodo == "GET" then
        local subtitulo, interlineado = web.metadatos()
        return self:json(cliente, '{"subtitulo":' .. jsonTexto(subtitulo) .. ',"interlineado":' .. jsonTexto(interlineado) .. '}')
    end
    if p.ruta == "/guardar" and p.metodo == "POST" then return self:recibirEdicion(cliente, p) end
    if p.ruta == "/importar" and p.metodo == "PUT" then return self:importarWord(cliente, p) end
    if p.ruta == "/cerrar" and p.metodo == "POST" then
        self:texto(cliente, 200, T.sesion_cerrada)
        self:avisar(T.navegador_cerro)
        if web.cerrar then web.cerrar() end
        return
    end
    self:texto(cliente, 404, T.no_existe)
end

function Servidor:autorizado(p)
    local cookie = p.cabeceras.cookie or ""
    return cookie:find("bshnw=" .. self.clave, 1, true) ~= nil
end

function Servidor:entrar(cliente, p)
    if p.consulta.pin == self.pin then
        self:avisar(self.T.conectado)
        return self:responder(cliente, 302, "text/plain", "", {
            "Set-Cookie: bshnw=" .. self.clave .. "; Path=/; SameSite=Strict", "Location: /" })
    end
    self:responder(cliente, 403, "text/html; charset=utf-8", self:paginaEntrar(p.consulta.pin ~= nil))
end

--- Lee largo bytes del cuerpo y se los pasa a escribir(datos). Devuelve true si llegaron todos.
local function leerCuerpo(cliente, largo, escribir)
    local resto = largo
    while resto > 0 do
        local datos, err, parcial = cliente:receive(math.min(resto, TROZO))
        datos = datos or parcial
        if datos and #datos > 0 then
            escribir(datos)
            resto = resto - #datos
        end
        if err and (err ~= "timeout" or not datos or #datos == 0) then return false end
    end
    return true
end

--- Recibe el Markdown completo de la nota activa.
function Servidor:recibirEdicion(cliente, p)
    local T = self.T
    local largo = tonumber(p.cabeceras["content-length"] or "")
    if not largo then return self:texto(cliente, 411, T.falta_tam) end
    if largo > M.MAX_NOTA then return self:texto(cliente, 400, T.muy_grande) end
    local partes = {}
    if not leerCuerpo(cliente, largo, function(datos) partes[#partes + 1] = datos end) then
        return self:texto(cliente, 400, T.incompleta)
    end
    local ok, err = self.editor_web.guardar(table.concat(partes), p.consulta.subtitulo, p.consulta.interlineado)
    if not ok then return self:texto(cliente, 500, tostring(err or T.no_guardo)) end
    self:texto(cliente, 200, T.guardado)
end

--- Importar documento de Word: el .docx llega entero a un archivo temporal y editor_web.importar
-- lo convierte (bsh_word). Responde { titulo, subtitulo, cuerpo, imagenes, tablas }.
function Servidor:importarWord(cliente, p)
    local T = self.T
    if not self.editor_web.importar then return self:texto(cliente, 404, T.no_existe) end
    local largo = tonumber(p.cabeceras["content-length"] or "")
    if not largo then return self:texto(cliente, 411, T.falta_tam) end
    if largo > M.MAX_DOCX then return self:texto(cliente, 400, T.docx_grande) end
    local nombre = M.limpiarNombre(p.consulta.n) or "documento.docx"
    local tmp = (self.temporal or "/tmp") .. "/bsh_notasweb.docx"
    local f = io.open(tmp, "wb")
    if not f then return self:texto(cliente, 500, T.docx_tmp) end
    local completo = leerCuerpo(cliente, largo, function(datos) f:write(datos) end)
    f:close()
    if not completo then
        os.remove(tmp)
        return self:texto(cliente, 400, T.docx_incompleto)
    end
    local ok, r, err = pcall(self.editor_web.importar, tmp, nombre)
    os.remove(tmp)
    if not ok or not r then
        logger.warn("[notasweb] importar Word:", ok and err or r)
        return self:texto(cliente, 400, T.docx_mal .. tostring(ok and err or T.docx_error))
    end
    local omitido = r.omitido or {}
    self:avisar(T.importado)
    self:json(cliente, '{"titulo":' .. jsonTexto(r.titulo) .. ',"subtitulo":' .. jsonTexto(r.subtitulo)
        .. ',"cuerpo":' .. jsonTexto(r.cuerpo) .. ',"imagenes":' .. tostring(tonumber(omitido.imagenes) or 0)
        .. ',"tablas":' .. tostring(tonumber(omitido.tablas) or 0) .. '}')
end

--- Páginas ------------------------------------------------------------------------------------

function Servidor:pagina()
    if not self.html then
        self.html = Textos.traducirPagina(require("bsh_notasweb_html").html(), self.idioma, html(self.marca))
    end
    return self.html
end

local ESTILO = [[
*{box-sizing:border-box}
body{font-family:system-ui,-apple-system,"Segoe UI",Roboto,sans-serif;margin:0;color:#1d1d1f;background:#f1f2f3}
header{background:#34474e;color:#fff;padding:14px 20px;font-size:18px;font-weight:600}
form{max-width:340px;margin:60px auto;background:#fff;padding:24px;border-radius:16px;text-align:center;border:1px solid #e1e3e5;box-shadow:0 4px 12px rgba(0,0,0,.05)}
form input{font-size:28px;letter-spacing:8px;width:160px;text-align:center;padding:8px;margin:12px 0;border:1px solid #bbb;border-radius:8px}
form button{font-size:16px;padding:10px 24px;border:0;border-radius:21px;background:#34474e;color:#fff;font-weight:600}
.error{color:#b3261e}
]]

function Servidor:paginaEntrar(error)
    local T = self.T
    return '<!DOCTYPE html><html lang="' .. self.idioma .. '"><head><meta charset="utf-8">'
        .. '<meta name="viewport" content="width=device-width,initial-scale=1">'
        .. "<title>" .. html(self.marca) .. "</title><style>" .. ESTILO .. "</style></head><body>"
        .. "<header>" .. html(self.marca) .. " · Kindle</header>"
        .. '<form action="/entrar" method="get"><div>' .. html(T.entrar_pide) .. "</div>"
        .. '<input name="pin" inputmode="numeric" maxlength="4" autofocus autocomplete="off">'
        .. (error and '<div class="error">' .. html(T.entrar_mal) .. "</div>" or "")
        .. "<div><button>" .. html(T.entrar_boton) .. "</button></div></form></body></html>"
end

--- Encendido ----------------------------------------------------------------------------------

--- Dirección IP del Kindle en la red Wi-Fi, o nil.
function M.ip()
    local ok, socket = pcall(require, "socket")
    if ok and socket then
        local u = socket.udp()
        -- un socket UDP «conectado» no envía nada, pero muestra la dirección que usaría
        if u and u:setpeername("192.168.0.1", 80) then
            local ip = u:getsockname()
            u:close()
            if ip and ip ~= "0.0.0.0" and ip ~= "127.0.0.1" then return ip end
        end
    end
    local p = io.popen("ifconfig wlan0 2>/dev/null")
    if p then
        local s = p:read("*a") or ""
        p:close()
        return s:match("inet addr:(%d+%.%d+%.%d+%.%d+)") or s:match("inet (%d+%.%d+%.%d+%.%d+)")
    end
end

local function cortafuegos(puerto, accion)
    os.execute(string.format("iptables -%s INPUT -p tcp --dport %d -m conntrack --ctstate NEW,ESTABLISHED -j ACCEPT", accion, puerto))
    os.execute(string.format("iptables -%s OUTPUT -p tcp --sport %d -m conntrack --ctstate ESTABLISHED -j ACCEPT", accion, puerto))
end

--- Enciende el servidor en el primer puerto libre. Devuelve true, o nil y el error.
function Servidor:iniciar()
    local Device = require("device")
    local UIManager = require("ui/uimanager")
    local SimpleTCPServer = require("ui/message/simpletcpserver")
    local ultimo_error
    for _, puerto in ipairs(M.PUERTOS) do
        local tcp = SimpleTCPServer:new{ host = "*", port = puerto,
            receiveCallback = function(datos, cliente) self:atender(datos, cliente) end }
        local ok, err = tcp:start()
        if ok then
            self.tcp, self.puerto = tcp, puerto
            self.kindle = Device:isKindle()
            if self.kindle then cortafuegos(puerto, "A") end
            UIManager:insertZMQ(tcp)
            return true
        end
        ultimo_error = err
    end
    return nil, ultimo_error
end

function Servidor:direccion()
    return "http://" .. (M.ip() or "?") .. ":" .. tostring(self.puerto)
end

function Servidor:detener()
    if not self.tcp then return end
    local UIManager = require("ui/uimanager")
    UIManager:removeZMQ(self.tcp)
    pcall(self.tcp.stop, self.tcp)
    if self.kindle then cortafuegos(self.puerto, "D") end
    self.tcp = nil
end

M.Servidor = Servidor

return M
