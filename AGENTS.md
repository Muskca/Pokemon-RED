# Pokémon RED • Diseño e interacción

Para todo trabajo de UI/UX, incluidas revisiones, leer `.agents/skills/ui-ux-pro-max/SKILL.md` y consultar la base local con Python 3 desde la raíz. Por ejemplo

    python .agents/skills/ui-ux-pro-max/scripts/search.py "keyboard focus" --domain ux

La versión probada en el entorno de trabajo proviene de https://github.com/nextlevelbuilder/ui-ux-pro-max-skill, CLI 2.15.0 para Codex. La instalación es local. Si falta al iniciar una tarea de UI/UX, revisar el paquete e instalar en una carpeta temporal vacía con `npm install -g ui-ux-pro-max-cli@2.15.0 --ignore-scripts` y `uipro init --ai codex --offline`. Copiar únicamente el directorio generado .agents/skills/ui-ux-pro-max a la misma ruta del proyecto sin sobrescribir personalizaciones. Mantener la herramienta local. Validar desde la raíz con `python .agents/skills/ui-ux-pro-max/scripts/validate_data.py`.

- Las decisiones de Tomás y las referencias aprobadas prevalecen sobre recomendaciones genéricas. Presentar los hallazgos y esperar aprobación explícita antes de cambiar una interfaz. Si falta una referencia, indicar qué queda sin verificar.
- Mantener C++ y Qt 6 nativos. Adaptar criterios a layouts de Qt, escalado DPI, foco visible, teclado, accesibilidad y temporizadores. Evitar dependencias web y cambios de motor por sugerencias de la herramienta.
- Conservar la gorra pixelada roja y blanca sobre azul, marca Pokémon RED, fondos, avatares y diseños aprobados. No sustituir recursos por aproximaciones.
- En el HUD integrado conservar la barra funcional (cargar, guardar, intercambiar pantallas, volumen, velocidad, tema y pantalla completa). Omitir la fila de demostración «Temas y sonido / In-Game». Mantener el reparto 69/31, equipo de seis y encuentros arriba a la derecha, táctil debajo y ficha al segundo de mantener el puntero. Sin captura externa.
- Comparar capturas de la compilación con la referencia al mismo tamaño y escala. Revisar recortes, controles, foco y datos reales. Distinguir prototipo, implementación y pruebas pendientes. Nunca declarar validada una pantalla sin evidencia.
- No versionar ROMs, partidas, tokens ni credenciales.
