--[[--
Notas para el editor web: dos almacenes con la misma forma y la sesión que usa el servidor.

Almacén:
    almacen:listar()      → { { id, titulo, cuerpo, referencia (o nil), editada (segundos) }, … }
    almacen:nota(id)      → { id, titulo, cuerpo, subtitulo, interlineado } o nil
    almacen:guardar(n)    → id, o nil y el error. n = { id (nil: nota nueva), cuerpo, subtitulo, interlineado }
    almacen:carpeta_texto → la carpeta, para mostrarla en el Kindle

M.carpeta(ruta) es el del plugin: lee y escribe los .md de una carpeta (bsh_exportar), sin base de
datos. M.usuario(usuario) es el de BSH-K3: pasa por bsh_usuario, que mantiene su índice al día.
Los dos escriben el mismo formato que BSH Notes: una cabecera YAML con el id, subtitulo e
interlineado, y el cuerpo en Markdown.

M.sesion(o) devuelve los callbacks editor_web del servidor, como los de BSH Text Editor 2
(bshtexteditor_editor.lua): la sesión empieza en la lista, /nota elige la nota activa, /nueva o
/importar dejan una nota nueva sin guardar y /guardar escribe la activa (o crea la nueva).
--]]--

local Exportar = require("bsh_exportar")
local Marcas = require("bsh_marcas")
local lfs = require("libs/libkoreader-lfs")

local M = {}

--- ¿Tiene el cuerpo marcas que solo escribe el editor web (subrayado <u>, tachado ~~, alineación o
-- sangría <!--centro sangria:1-->)? Los editores sencillos las mostrarían como texto.
function M.tieneFormatoWeb(cuerpo)
    cuerpo = cuerpo or ""
    return cuerpo:find("<u>", 1, true) ~= nil or cuerpo:find("~~", 1, true) ~= nil
        or cuerpo:find("<!%-%-[^\n]-%-%->") ~= nil
end

--- Extracto para la lista: sin la primera línea (el título), sin marcas, hasta 180 caracteres.
function M.extracto(cuerpo)
    local texto = Marcas.plano(((cuerpo or ""):gsub("^%s*[^\n]*\n?", "", 1)))
    local cantidad = 0
    texto = texto:gsub("[^\128-\191][\128-\191]*", function(c)
        cantidad = cantidad + 1
        return cantidad <= 180 and c or ""
    end)
    return cantidad > 180 and (texto .. "…") or texto
end

--- Almacén de una carpeta de .md ------------------------------------------------------------

local Carpeta = {}
Carpeta.__index = Carpeta

function M.carpeta(ruta)
    return setmetatable({ ruta = ruta, carpeta_texto = ruta, rutas = {}, ids = {}, siguiente = 1 }, Carpeta)
end

--- Prepara la carpeta (la crea si no existe). Devuelve true, o nil y el error.
function Carpeta:preparar()
    if lfs.attributes(self.ruta, "mode") == "directory" then return true end
    local ok, err = lfs.mkdir(self.ruta)
    if not ok then return nil, err or ("no se pudo crear " .. self.ruta) end
    return true
end

-- En la sesión cada archivo tiene un número propio (el de la página), aunque su cabecera no
-- tenga id o dos copias del mismo .md compartan uno.
function Carpeta:_idDe(ruta)
    local id = self.ids[ruta]
    if not id then
        id = self.siguiente
        self.siguiente = id + 1
        self.ids[ruta], self.rutas[id] = id, ruta
    end
    return id
end

function Carpeta:_archivos()
    local out = {}
    if lfs.attributes(self.ruta, "mode") ~= "directory" then return out end
    for archivo in lfs.dir(self.ruta) do
        if archivo:match("%.[mM][dD]$") and archivo:sub(1, 1) ~= "." then
            local ruta = self.ruta .. "/" .. archivo
            local a = lfs.attributes(ruta)
            if a and a.mode == "file" then out[#out + 1] = { ruta = ruta, mtime = a.modification } end
        end
    end
    table.sort(out, function(a, b) return a.ruta < b.ruta end)
    return out
end

function Carpeta:listar()
    local lista = {}
    for _, f in ipairs(self:_archivos()) do
        local cab, cuerpo = Exportar.leer(f.ruta)
        if cuerpo then
            lista[#lista + 1] = { id = self:_idDe(f.ruta), titulo = Marcas.titulo(cuerpo), cuerpo = cuerpo,
                referencia = cab and cab.referencia ~= "" and cab.referencia or nil,
                editada = cab and Exportar.aSegundos(cab.editada) or f.mtime }
        end
    end
    table.sort(lista, function(a, b)
        if (a.editada or 0) ~= (b.editada or 0) then return (a.editada or 0) > (b.editada or 0) end
        return a.id < b.id
    end)
    return lista
end

function Carpeta:nota(id)
    local ruta = self.rutas[tonumber(id) or -1]
    if not ruta then return nil end
    local cab, cuerpo = Exportar.leer(ruta)
    if not cuerpo then return nil end
    cab = cab or {}
    return { id = id, titulo = Marcas.titulo(cuerpo), cuerpo = cuerpo, subtitulo = cab.subtitulo or "",
        interlineado = cab.interlineado }
end

--- El id de cabecera para una nota nueva: uno más que el mayor de la carpeta.
function Carpeta:_nuevoIdCabecera()
    local mayor = 0
    for _, f in ipairs(self:_archivos()) do
        local cab = Exportar.leer(f.ruta)
        local id = cab and tonumber(cab.id)
        if id and id > mayor then mayor = id end
    end
    return mayor + 1
end

function Carpeta:guardar(n)
    local ahora = os.time()
    local ruta = n.id and self.rutas[n.id]
    if ruta then
        local ok, err = Exportar.reemplazarCuerpo(ruta, n.cuerpo, ahora, n.subtitulo, { interlineado = n.interlineado })
        if not ok then return nil, err end
        return n.id
    end
    local ok, err = self:preparar()
    if not ok then return nil, err end
    local nueva = { id = self:_nuevoIdCabecera(), titulo = Marcas.titulo(n.cuerpo), cuerpo = n.cuerpo,
        subtitulo = n.subtitulo, interlineado = n.interlineado, creada = ahora, editada = ahora }
    ruta = Exportar.rutaNueva(self.ruta, nueva)
    ok, err = Exportar.escribir(ruta, Exportar.contenido(nueva))
    if not ok then return nil, err end
    return self:_idDe(ruta)
end

--- Almacén de BSH-K3 (bsh_usuario) ------------------------------------------------------------

local Usuario = {}
Usuario.__index = Usuario

--- usuario: el de bsh_usuario. referencia(n): texto del vínculo bíblico de una nota, o nil.
function M.usuario(usuario, referencia)
    return setmetatable({ usuario = usuario, referencia = referencia, carpeta_texto = usuario.carpeta }, Usuario)
end

function Usuario:preparar()
    pcall(self.usuario.sincronizar, self.usuario) -- lo que cambió en BSH Notes desde el PC
    return true
end

function Usuario:listar()
    local lista = {}
    for _, n in ipairs(self.usuario:todasLasNotas()) do
        lista[#lista + 1] = { id = n.id, titulo = n.titulo, cuerpo = n.cuerpo,
            referencia = self.referencia and self.referencia(n) or nil, editada = n.editada }
    end
    return lista
end

function Usuario:nota(id)
    local n = id and self.usuario:nota(id)
    if not n then return nil end
    local cab = self.usuario:cabecera(n.id)
    return { id = n.id, titulo = n.titulo, cuerpo = n.cuerpo, subtitulo = cab.subtitulo or "",
        interlineado = cab.interlineado }
end

function Usuario:guardar(n)
    return self.usuario:guardarNota{ id = n.id, titulo = Marcas.titulo(n.cuerpo), cuerpo = n.cuerpo,
        subtitulo = n.subtitulo, interlineado = n.interlineado }
end

--- Sesión ---------------------------------------------------------------------------------------

--- o: { almacen, textos (bsh_notasweb_textos.para), importar = function(ruta, nombre) (bsh_word.leer),
-- al_evento = function(texto), al_cerrar = function() }. Devuelve la tabla editor_web del servidor;
-- su campo guardadas cuenta las notas que se guardaron en la sesión.
function M.sesion(o)
    local almacen, T = o.almacen, o.textos
    local s = { guardadas = 0 }
    local activa, cuerpo, subtitulo, interlineado -- la nota activa (nil: nueva) y su contenido

    local function poner(n)
        activa = n and n.id or nil
        cuerpo = n and n.cuerpo or ""
        subtitulo = n and n.subtitulo or ""
        interlineado = n and n.interlineado or "1.15"
    end
    poner(nil)

    function s.listar()
        local lista = almacen:listar()
        for _, n in ipairs(lista) do
            n.extracto = M.extracto(n.cuerpo)
            n.referencia = n.referencia or T.nota_libre
            n.editada_texto = n.editada and os.date(T.fecha, n.editada) or ""
        end
        return lista
    end
    function s.seleccionar(id)
        local n = id and almacen:nota(id)
        if not n then return nil, T.no_existe_nota end
        poner(n)
        return true, n
    end
    function s.nueva()
        poner(nil)
        return true
    end
    function s.leer() return cuerpo end
    function s.metadatos() return subtitulo, interlineado end
    function s.guardar(texto, sub, il)
        if s.cerrada then return nil, T.termino end
        if not texto:find("%S") then
            if activa then return nil, T.vacia end
            cuerpo, subtitulo, interlineado = texto, sub or "", il
            return true
        end
        sub = sub == nil and subtitulo or sub
        il = il == nil and interlineado or il
        local nueva = activa == nil
        local id, err = almacen:guardar{ id = activa, cuerpo = texto, subtitulo = sub, interlineado = il }
        if not id then return nil, err end
        activa, cuerpo, subtitulo, interlineado = id, texto, sub, il
        s.guardadas = s.guardadas + 1
        if o.al_evento then
            o.al_evento(require("bsh_notasweb_textos").poner(nueva and T.creada or T.guardada, Marcas.titulo(texto)))
        end
        return true
    end
    -- Word: se convierte y queda como nota nueva sin guardar (la página la guarda con su nombre)
    if o.importar then
        function s.importar(ruta, nombre)
            local r, err = o.importar(ruta, nombre)
            if r then poner(nil) end
            return r, err
        end
    end
    function s.cerrar()
        s.cerrada = true
        if o.al_cerrar then o.al_cerrar() end
    end
    return s
end

return M
