--[[--
Teclas globales del Kindle 3, leídas antes que cualquier pantalla con el gancho de entrada de
KOReader (Input:registerEventAdjustHook), sin cambiar el núcleo:

  * Home: vuelve a la Biblia desde cualquier pantalla o menú (en la edición de una nota, antes
    pregunta si guardar). La tecla no llega a las pantallas: así ningún campo de texto la usa.
  * Back mantenido EMERGENCIA segundos: cierre de emergencia, sin confirmar. Una pulsación corta
    sigue llegando a las pantallas como siempre (cerrar, volver); las repeticiones de la tecla
    mantenida no llegan.
  * Música (como el reproductor original del Kindle): Alt + Espacio reproduce o pausa, Alt + F
    pasa a la siguiente, Alt + M abre el reproductor. Mientras se escribe (cuadro de texto o
    editor de notas) Alt sigue escribiendo como siempre. Las teclas de volumen suben o bajan el
    volumen de la música: KOReader no abre su dispositivo en el K3, se abre aquí.

El gancho no se puede quitar: queda instalado y, sin app abierta, no hace nada.
--]]--

local Device = require("device")
local UIManager = require("ui/uimanager")

local Teclas = {}

Teclas.EMERGENCIA = 5 -- segundos con Back pulsado

local EV_KEY = 1
local PULSADA, SUELTA = 1, 0

local acciones = nil -- { al_inicio = function(), al_emergencia = function() }
local instalado = false
local cuenta_atras = nil

local function cancelar()
    if cuenta_atras then
        UIManager:unschedule(cuenta_atras)
        cuenta_atras = nil
    end
end

local ALT_MUSICA = { [" "] = "alternar", F = "siguiente", M = "abrir" }
local VOLUMEN = { [114] = "VMinus", [115] = "VPlus" } -- KEY_VOLUMEDOWN / KEY_VOLUMEUP

--- ¿Se está escribiendo? (cuadro de texto, teclado en pantalla o el editor de notas)
local function escribiendo()
    local top = UIManager:getNthTopWidget()
    if not top then return false end
    return top._input_widget ~= nil or top.pedirSalida ~= nil or top.name == "VirtualKeyboard"
end

local function musica(accion)
    UIManager:nextTick(function()
        if acciones and acciones.al_musica then acciones.al_musica(accion) end
    end)
end

--- Lo que hace cada tecla. Se separa del gancho para poder probarlo sin dispositivo.
-- mods: los modificadores de Input (Alt pulsada…). Devuelve true si la tecla queda anulada (no
-- debe llegar a las pantallas).
function Teclas.procesar(nombre, valor, mods)
    if not acciones then return false end
    if (nombre == "VPlus" or nombre == "VMinus") and acciones.al_musica then
        if valor == PULSADA then musica(nombre == "VPlus" and "subir" or "bajar") end
        return true
    end
    if ALT_MUSICA[nombre] and mods and mods.Alt and acciones.al_musica and not escribiendo() then
        if valor == PULSADA then musica(ALT_MUSICA[nombre]) end
        return true -- ni la pulsación, ni la repetición, ni la suelta llegan a las pantallas
    end
    if nombre == "Back" then
        if valor == PULSADA and not cuenta_atras then
            cuenta_atras = function()
                cuenta_atras = nil
                if acciones and acciones.al_emergencia then acciones.al_emergencia() end
            end
            UIManager:scheduleIn(Teclas.EMERGENCIA, cuenta_atras)
        elseif valor == SUELTA then
            cancelar()
        else
            -- repetición mientras se mantiene: si llegara, cerraría una pantalla tras otra
            return true
        end
        return false
    elseif nombre == "Home" then
        if valor == PULSADA then
            UIManager:nextTick(function()
                if acciones and acciones.al_inicio then acciones.al_inicio() end
            end)
        end
        return true -- ni la pulsación ni la suelta llegan a las pantallas
    end
    return false
end

--- El dispositivo de las teclas de volumen («volume» en /proc/bus/input/devices; event2 en el K3).
local function abrirVolumen()
    local f = io.open("/proc/bus/input/devices", "r")
    if not f then return end
    local texto = f:read("*a")
    f:close()
    for bloque in (texto .. "\n\n"):gmatch("(.-)\n\n") do
        if bloque:match('N: Name="volume"') then
            local ev = bloque:match("Handlers=.-(event%d+)")
            if ev then
                local ok, err = pcall(Device.input.open, Device.input, "/dev/input/" .. ev)
                if not ok then require("logger").warn("[BSH-K3] teclas de volumen:", err) end
            end
            return
        end
    end
end

--- Activa las teclas globales. o: { al_inicio, al_emergencia, al_musica(accion) }.
function Teclas.activar(o)
    acciones = o
    if instalado or not Device:hasKeys() then return end
    instalado = true
    -- solo con música (el K3): los Kindle sin audio no tienen teclas de volumen
    if Device:isKindle() and o.al_musica then pcall(abrirVolumen) end
    Device.input:registerEventAdjustHook(function(input, ev)
        if ev.type ~= EV_KEY or not acciones then return end
        -- las teclas de volumen no están en el mapa de KOReader del K3 (llegan como 114/115)
        local nombre = input.event_map[ev.code] or VOLUMEN[ev.code]
        if nombre and Teclas.procesar(nombre, ev.value, input.modifiers) then
            ev.code = 0 -- sin nombre en el mapa: KOReader la ignora
        end
    end)
end

function Teclas.desactivar()
    cancelar()
    acciones = nil
end

return Teclas
