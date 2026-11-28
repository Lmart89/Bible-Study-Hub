--[[--
Cabecera de un MP3: dónde empieza el audio, cuánto dura y cuántos bytes por segundo tiene. Lo usan
el motor de música (para saltar reabriendo el archivo en el byte exacto) y la lista de canciones
(duraciones). Sin dependencias: corre también en el motor, fuera de KOReader.

    local Mp3 = require("bsh_k3_mp3")
    local info = Mp3.analizar("/mnt/us/music/x.mp3")
    -- info = { inicio, dur, bps, kbps, vbr } o nil, motivo

Duración: el número de tramas de la cabecera Xing/Info o VBRI si la hay; si no, tasa fija (bytes
de audio × 8 / kbps). Salta la etiqueta ID3v2 del principio y descuenta la ID3v1 del final.
--]]--

local bit = require("bit")

local Mp3 = {}

local BITRATES = {
    [1] = { 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320 }, -- MPEG1 capa III
    [2] = { 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160 },     -- MPEG2/2.5 capa III
}
local MUESTREOS = { [3] = { 44100, 48000, 32000 }, [2] = { 22050, 24000, 16000 }, [0] = { 11025, 12000, 8000 } }

local function be32(s, i)
    local a, b, c, d = s:byte(i, i + 3)
    return ((a * 256 + b) * 256 + c) * 256 + d
end

function Mp3.analizar(ruta)
    local f = io.open(ruta, "rb")
    if not f then return nil, "no se pudo abrir" end
    local tam = f:seek("end")
    f:seek("set", 0)
    local cab = f:read(10) or ""
    local inicio = 0
    if cab:sub(1, 3) == "ID3" and #cab == 10 then
        local a, b, c, d = cab:byte(7, 10)
        inicio = ((a * 128 + b) * 128 + c) * 128 + d + 10
        if bit.band(cab:byte(6), 0x10) ~= 0 then inicio = inicio + 10 end
    end
    f:seek("set", inicio)
    local bloque = f:read(65536) or ""
    local fin = tam
    if tam > 128 then
        f:seek("end", -128)
        if (f:read(3) or "") == "TAG" then fin = tam - 128 end
    end
    f:close()

    for i = 1, #bloque - 200 do
        local b1, b2, b3, b4 = bloque:byte(i, i + 3)
        if b1 == 0xFF and bit.band(b2, 0xE0) == 0xE0 then
            local ver = bit.band(bit.rshift(b2, 3), 3)        -- 3 = MPEG1, 2 = MPEG2, 0 = MPEG2.5
            local capa = bit.band(bit.rshift(b2, 1), 3)       -- 1 = capa III
            local ibr = bit.rshift(b3, 4)
            local isr = bit.band(bit.rshift(b3, 2), 3)
            if ver ~= 1 and capa == 1 and ibr > 0 and ibr < 15 and isr < 3 then
                local kbps = BITRATES[ver == 3 and 1 or 2][ibr]
                local sr = MUESTREOS[ver][isr + 1]
                local spf = ver == 3 and 1152 or 576
                local mono = bit.rshift(b4, 6) == 3
                local lado = ver == 3 and (mono and 17 or 32) or (mono and 9 or 17)
                local x = i + 4 + lado
                local etiqueta = bloque:sub(x, x + 3)
                local datos = fin - (inicio + i - 1)
                local dur, vbr
                if etiqueta == "Xing" or etiqueta == "Info" then
                    local flags = be32(bloque, x + 4)
                    if bit.band(flags, 1) ~= 0 then
                        dur = be32(bloque, x + 8) * spf / sr
                        vbr = etiqueta == "Xing"
                    end
                elseif bloque:sub(i + 36, i + 39) == "VBRI" then
                    dur = be32(bloque, i + 36 + 14) * spf / sr
                    vbr = true
                end
                if not dur or dur <= 0 then
                    dur = datos * 8 / (kbps * 1000)
                    vbr = false
                end
                return {
                    inicio = inicio + i - 1, dur = dur, bps = datos / dur,
                    kbps = math.floor(datos * 8 / dur / 1000 + 0.5), vbr = vbr,
                }
            end
        end
    end
    return nil, "no se encontró una trama MP3"
end

--- «2:41», «1:02:05».
function Mp3.tiempo(seg)
    seg = math.max(0, math.floor((seg or 0) + 0.5))
    local h, m, s = math.floor(seg / 3600), math.floor(seg / 60) % 60, seg % 60
    if h > 0 then return string.format("%d:%02d:%02d", h, m, s) end
    return string.format("%d:%02d", m, s)
end

return Mp3
