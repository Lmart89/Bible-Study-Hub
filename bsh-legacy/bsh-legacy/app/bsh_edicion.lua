-- Edición bsh-legacy (tools/armar_bsh_legacy.py): Kindle sin pantalla táctil (K4, K5…) sobre el
-- KOReader instalado. Ver bsh_edicion en bsh_k3_src.
return {
    nombre = "Bible Study Hub",
    prefijo = "bsh-legacy",
    musica = false, -- estos Kindle no tienen audio
    reposo_posicion = 36,
    contraste_alto = true, -- en el K4 el gris fino cuesta leerlo (prueba del usuario, 2026-11-30)
    panel_simple = true, -- panel lateral reorganizado por el usuario (2026-11-30)
    ficha_lectura = true, -- Ajustes de lectura como ficha flotante (2026-11-30)
    previa_ficha = true, -- vista previa de versículos con el mismo estilo (2026-11-30)
    notas_pestanas = true, -- Notas con dos pestañas y tarjetas (2026-11-30)
}
