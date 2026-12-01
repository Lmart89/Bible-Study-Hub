--[[--
Marcas sencillas de las notas → HTML (plan §2, «Estilos de las notas»).

KOReader no tiene un editor de texto con formato, pero sí muestra HTML: la nota se escribe
con marcas en el teclado y se ve ya formateada.

    **texto**   negrita              # Título    título
    *texto*     cursiva              - elemento  lista
    ==texto==   resaltado            > cita      cita con sangría
    Jn 3:16     enlace al versículo (también «1 Co 13:4», «Juan 3.16», «Salmos 23:1»)
    Jn 1:1-11   enlace al pasaje (la vista previa lo muestra entero)

Las líneas seguidas forman un párrafo (con salto de línea); una línea en blanco lo cierra.
--]]--

local Libros = require("bsh_libros")

local M = {}

local function escapar(s)
    return (s:gsub("&", "&amp;"):gsub("<", "&lt;"):gsub(">", "&gt;"))
end

-- «Jn 3:16», «1 Co 13:4», «Juan 3.16»: nombre (con número delante opcional) + capítulo + versículo.
-- [^%s%d%p<>] acepta letras con tilde (bytes UTF-8, que no son %p).
local REFERENCIA = "(%d?%s?[^%s%d%p<>][^%s%d%p<>]*)%s(%d+)[:%.](%d+)"

local GUION_LARGO = "\226\128\147" -- «–»

--- «Jn 1:1-11» o «Jn 1:1–11»: el enlace ya hecho para «Jn 1:1» y, justo detrás, el guion y el último
-- versículo. Se mete dentro del enlace (verso://libro-cap-verso-hasta) para que la vista previa
-- muestre el pasaje entero.
local function conRango(html, patron_guion, guion)
    return (html:gsub('<a href="verso://(%d+)%-(%d+)%-(%d+)">([^<]*)</a>%s*' .. patron_guion .. '%s*(%d+)',
        function(libro, cap, verso, texto, hasta)
            if tonumber(hasta) <= tonumber(verso) then return nil end
            return string.format('<a href="verso://%s-%s-%s-%s">%s%s%s</a>', libro, cap, verso, hasta, texto, guion, hasta)
        end))
end

local function enlazar(texto)
    local html = texto:gsub(REFERENCIA, function(nombre, cap, verso)
        local espacio, limpio = nombre:match("^(%s*)(.-)$")
        -- al menos 2 letras: «a 3:2» no es una referencia
        local libro = #limpio:gsub("^%d%s*", "") >= 2 and Libros.buscar(limpio)
        if not libro then return nil end -- deja el texto tal cual
        return string.format('%s<a href="verso://%d-%s-%s">%s %s:%s</a>', espacio, libro, cap, verso, limpio, cap, verso)
    end)
    return conRango(conRango(html, "%-", "-"), GUION_LARGO, "–")
end

--- Último versículo de un rango escrito en el texto de un enlace («Juan 14:19–26», «Is 48.6-7»,
-- «2Sa 7:1-16»), o nil si no es un rango (o si cruza capítulos, como «Gn 1:1–2:3»).
function M.finDeRango(texto)
    local t = tostring(texto or ""):gsub("<[^>]*>", ""):gsub(GUION_LARGO, "-"):gsub("&#8211;", "-"):gsub("&ndash;", "-")
    local desde, hasta = t:match("%d[:%.](%d+)%s*%-%s*(%d+)%s*$")
    if desde and tonumber(hasta) > tonumber(desde) then return tonumber(hasta) end
end

--- Enlaces de los módulos (comentarios, diccionarios): verso://libro-cap-verso con un rango en su
-- texto pasan a verso://libro-cap-verso-hasta, para que la vista previa muestre el pasaje entero.
function M.rangosEnEnlaces(html)
    return (tostring(html or ""):gsub('(<a%s[^>]-href=")verso://(%d+)%-(%d+)%-(%d+)("[^>]*>)(.-)(</a>)',
        function(abre, libro, cap, verso, resto, texto, cierra)
            local hasta = M.finDeRango(texto)
            if not hasta or hasta <= tonumber(verso) then return nil end
            return abre .. "verso://" .. libro .. "-" .. cap .. "-" .. verso .. "-" .. hasta .. resto .. texto .. cierra
        end))
end

local function enLinea(texto)
    texto = escapar(texto)
    texto = texto:gsub("%*%*(.-)%*%*", "<b>%1</b>")
    texto = texto:gsub("%*([^%*]+)%*", "<i>%1</i>")
    texto = texto:gsub("==(.-)==", '<span class="res">%1</span>')
    return enlazar(texto)
end

--- Cuerpo de la nota (con marcas) → HTML.
function M.html(cuerpo)
    local out = {}
    local parrafo, lista, cita = {}, {}, {}
    local function cerrar()
        if #parrafo > 0 then out[#out + 1] = "<p>" .. table.concat(parrafo, "<br/>") .. "</p>" end
        if #lista > 0 then out[#out + 1] = "<ul><li>" .. table.concat(lista, "</li><li>") .. "</li></ul>" end
        if #cita > 0 then out[#out + 1] = "<blockquote>" .. table.concat(cita, "<br/>") .. "</blockquote>" end
        parrafo, lista, cita = {}, {}, {}
    end
    for linea in ((cuerpo or "") .. "\n"):gmatch("([^\n]*)\n") do
        linea = linea:gsub("%s+$", "")
        local titulo = linea:match("^#+%s+(.+)$")
        local elemento = linea:match("^%s*[-•]%s+(.+)$")
        local citado = linea:match("^>%s?(.*)$")
        if linea:match("^%s*$") then
            cerrar()
        elseif titulo then
            cerrar()
            out[#out + 1] = "<h3>" .. enLinea(titulo) .. "</h3>"
        elseif elemento then
            if #parrafo > 0 or #cita > 0 then cerrar() end
            lista[#lista + 1] = enLinea(elemento)
        elseif citado then
            if #parrafo > 0 or #lista > 0 then cerrar() end
            cita[#cita + 1] = enLinea(citado)
        else
            if #lista > 0 or #cita > 0 then cerrar() end
            parrafo[#parrafo + 1] = enLinea(linea)
        end
    end
    cerrar()
    return table.concat(out, "\n")
end

--- Texto sin marcas (para extractos y títulos).
function M.plano(cuerpo)
    local t = (cuerpo or ""):gsub("<!%-%-.-%-%->", ""):gsub("</?u>", ""):gsub("~~", "")
    t = t:gsub("%*%*", ""):gsub("==", ""):gsub("%*", "")
    t = t:gsub("\n[#>-]+%s*", "\n"):gsub("^[#>-]+%s*", "")
    return (t:gsub("%s+", " "):gsub("^ ", ""):gsub(" $", ""))
end

--- Título de una nota: su primera línea con texto, sin marcas, hasta 60 caracteres.
function M.titulo(cuerpo)
    for linea in ((cuerpo or "") .. "\n"):gmatch("([^\n]*)\n") do
        local t = M.plano(linea)
        if t ~= "" then
            if #t > 60 then
                t = t:sub(1, 60):gsub("[\128-\191]*$", ""):gsub("[\192-\255]$", "") .. "…"
            end
            return t
        end
    end
    return "Nota sin título"
end

M.AYUDA = [[Marcas para dar formato:

**negrita**     *cursiva*     ==resaltado==
# Título
- elemento de lista
> cita

Las referencias como Jn 3:16 o 1 Co 13:4 se convierten en enlaces al versículo.
Una línea en blanco separa párrafos.]]

return M
