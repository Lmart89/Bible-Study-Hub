--[[--
Nuestro Pan Diario (nuestropandiario.org) y Our Daily Bread (odb.org): su página del día se arma en
el navegador con JavaScript, así que el HTML no trae el texto. El feed RSS sí da la lista de días
(con solo el primer párrafo), y cada día completo se pide a la API pública del ministerio:

    https://api.experience.odb.org/devotionals/v2?site_id=2&status=publish&on=11-17-2026

que devuelve JSON con title, content, passage_reference, verse, response, thought, author_name y
bible_in_a_year_references. Aquí se arma con eso la «página» que entiende bsh_devocional (Dev.dia).

    ODB.url(entrada)            → dirección de la API para esa entrada del feed, o nil si no es de ODB
    ODB.leer(json, decodificar) → { secciones, lecturas, etiqueta_lecturas }, o nil y el error
--]]--

local ODB = {}

ODB.API = "https://api.experience.odb.org/devotionals/v2"
-- sitio de cada dominio en la API (2 = español, 1 = inglés)
ODB.SITIOS = { ["nuestropandiario.org"] = 2, ["odb.org"] = 1 }
local TEXTOS = {
    [2] = { pasaje = "Lectura", reflexion = "Reflexiona y ora", autor = "Autor", lecturas = "La Biblia en un año" },
    [1] = { pasaje = "Today's Scripture", reflexion = "Reflect & Pray", autor = "Author", lecturas = "Bible in a Year" },
}

--- El sitio de la API para una dirección (de la entrada o del feed), o nil.
function ODB.sitio(direccion)
    local host = (direccion or ""):match("^%a+://([^/:]+)")
    if not host then return nil end
    host = host:lower():gsub("^www%.", "")
    return ODB.SITIOS[host]
end

--- Dirección de la API para una entrada del feed (con enlace de ODB y clave «2026-11-17»), o nil.
function ODB.url(entrada)
    local sitio = ODB.sitio(entrada and entrada.enlace)
    local a, m, d = ((entrada and entrada.clave) or ""):match("^(%d%d%d%d)%-(%d%d)%-(%d%d)$")
    if not sitio or not a then return nil end
    return string.format("%s?site_id=%d&status=publish&on=%s-%s-%s", ODB.API, sitio, m, d, a)
end

local function vacio(s)
    return type(s) ~= "string" or s:gsub("<[^>]*>", ""):match("^%s*$") ~= nil
end

local function escapar(s)
    return (s:gsub("&", "&amp;"):gsub("<", "&lt;"):gsub(">", "&gt;"))
end

--- JSON de la API → página para Dev.dia. decodificar(texto) → tabla (dkjson.decode o similar).
function ODB.leer(texto, decodificar)
    local ok, datos = pcall(decodificar, texto or "")
    if not ok or type(datos) ~= "table" then return nil, "la respuesta del devocional no se pudo leer" end
    local d = datos[1] or (datos.content and datos)
    if type(d) ~= "table" or vacio(d.content) then return nil, "este día todavía no tiene devocional" end
    local t = TEXTOS[tonumber(d.site_id)] or TEXTOS[2]
    local h = {}
    if not vacio(d.passage_reference) then
        h[#h + 1] = "<p><b>" .. t.pasaje .. ":</b> " .. escapar(d.passage_reference) .. "</p>"
    end
    if not vacio(d.verse) then
        h[#h + 1] = "<blockquote>" .. d.verse .. "</blockquote>"
    end
    h[#h + 1] = d.content
    if not vacio(d.insights) then h[#h + 1] = d.insights end
    if not vacio(d.response) or not vacio(d.thought) then
        h[#h + 1] = "<h3>" .. t.reflexion .. "</h3>"
        if not vacio(d.response) then h[#h + 1] = "<p><i>" .. d.response .. "</i></p>" end
        if not vacio(d.thought) then h[#h + 1] = "<p><i>" .. d.thought .. "</i></p>" end
    end
    if not vacio(d.author_name) then
        h[#h + 1] = "<hr/><p>" .. t.autor .. ": " .. escapar(d.author_name) .. "</p>"
    end
    return {
        secciones = { {
            tipo = "devocional",
            titulo = type(d.title) == "string" and d.title or "",
            -- el libro del pasaje, para enlazar citas sin libro («(111:4)»)
            contexto = type(d.passage_reference) == "string" and d.passage_reference or nil,
            html = table.concat(h, "\n"),
        } },
        lecturas = type(d.bible_in_a_year_references) == "string" and d.bible_in_a_year_references or nil,
        etiqueta_lecturas = t.lecturas,
    }
end

return ODB
