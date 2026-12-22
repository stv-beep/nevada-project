# Nevada Video Editor

[English](README.md) · **Español**

<img src="assets/logo.svg" alt="Nevada Video Editor" width="440">

**Versión 0.8.4 · Windows x64 · En desarrollo**

Descarga la versión portátil para Windows desde [GitHub Releases](https://github.com/stv-beep/nevada-project/releases). Extrae todo el ZIP en una carpeta en la que puedas escribir y ejecuta `Nevada.exe`.

Nevada es un editor de vídeo ligero para cortar y mezclar material en una línea de tiempo multipista. Su flujo de edición y sus atajos de teclado están inspirados en VEGAS Pro 19. Puedes recortar vídeo y audio enlazados, mezclar dos tomas solapándolas y exportar un MP4 de hasta **3840 × 2160 a 60 fps**.

Nevada usa C++17, Qt Widgets y FFmpeg. Reduce la resolución de la vista previa para aligerar el procesamiento y exporta a partir de los medios originales. La interfaz está disponible en español e inglés. Selecciona **Opciones → Idioma / Language** y vuelve a abrir Nevada. La preferencia se guarda en `data/settings.ini` junto al ejecutable. Los diálogos de archivos nativos siguen el idioma de Windows.

Los recursos gráficos del proyecto incluyen un [logo horizontal con fondo transparente](assets/logo.png), un [símbolo vectorial](assets/icon.svg) y un [banner promocional](assets/banner.png).

![Nevada 0.4.1 con miniaturas continuas, audio enlazado y controles de pista](docs/nevada-0.4.1.png)

## Preajustes de exportación y marcadores

Configura el cuadro de exportación y elige **Guardar preajuste…** para reutilizar esos ajustes en otros proyectos. El preajuste guarda el formato, el encuadre, el codificador, la tasa de bits, el perfil de calidad y las opciones de audio y decodificación. El destino y la selección de tiempo se eligen en cada exportación. Si el codificador guardado no está disponible, elige uno disponible antes de exportar.

Abre **Insertar → Marcadores** para añadir, renombrar y eliminar marcadores. Pulsa **M** para añadir un marcador numerado en el cursor. Haz doble clic en un marcador del panel para saltar a él, o usa **Ctrl + Mayús + Izquierda / Derecha** para ir al anterior o al siguiente. Los marcadores se guardan en el proyecto.

## Medidor maestro estéreo

Nevada muestra los picos del canal izquierdo y derecho en dBFS junto a la vista previa durante la reproducción a velocidad normal. **CLIP** se enciende cuando la mezcla supera 0 dBFS y sigue encendido al detenerla. Después de ajustar el volumen de los clips o las pistas, haz clic en **CLIP** para borrar el aviso y reproduce el tramo otra vez.

Arrastra la barra de volumen junto a **M** y **S** en una pista de audio para ajustar su nivel de −60 a +24 dB. **0 dB** conserva el nivel original y un valor positivo sube todos los clips de la pista. Haz clic derecho en la cabecera y elige **Volumen de pista…** para introducir un valor exacto o **Restablecer volumen de pista** para volver a 0 dB.

## Corrección de color por clip

Haz clic derecho en un clip de vídeo o imagen fija y elige **Corrección de color…** para ajustar **Exposición**, **Contraste**, **Saturación** y **Temperatura**. La vista previa se actualiza al mover los deslizadores. Usa el deslizador de tiempo para revisar otro fotograma o **Mostrar original** para comparar. **Aplicar** guarda la corrección con el clip y la incluye en las exportaciones. Puedes deshacer la edición o usar **Restablecer todo** en el diálogo.

En el clip de origen, elige **Copiar corrección de color**. Para aplicarla a varios clips, selecciónalos con Ctrl y clic, haz clic derecho en uno de ellos y elige **Pegar corrección de color**. Puedes deshacer la operación en un paso y seguir ajustando cada clip por separado.

## Cambios en 0.8.0

Usa **Edición → Añadir texto…** para insertar un clip de texto en el cursor, o haz clic derecho en una pista de vídeo para colocarlo en el punto elegido. El clip dura cinco segundos al crearlo. Si ya hay otro clip en ese intervalo en la pista elegida, Nevada añade una pista **Textos** encima.

- Escribe una o varias líneas y elige fuente, tamaño, grosor, color, contorno y sombra. Arrastra sobre la vista previa del editor para colocar el texto, o ajusta X e Y como porcentajes del cuadro.
- Para cambiar el título, haz clic derecho sobre él y elige **Editar texto…**. Puedes moverlo, dividirlo, recortarlo o aplicarle un fundido con los controles de la línea de tiempo.
- Los títulos se guardan dentro del proyecto y se exportan con el vídeo o la portada. Las fuentes se toman del equipo que abre el proyecto. El texto tiene una posición fija durante cada clip y admite fundidos en sus extremos.

## Cambios en 0.7.0

Elige **9:16 · Shorts**, **1:1 · Cuadrado** o **16:9 · Horizontal** encima de la vista previa para editar con la relación de aspecto que necesites. La elección se guarda en el proyecto. **Ctrl + Z** deshace el cambio de formato.

Nevada lee la rotación guardada por el móvil para mostrar los clips verticales de pie en la vista previa y la exportación. Elige **9:16 · Shorts** si también quieres un lienzo vertical.

- **Rellenar** llena el cuadro con un recorte centrado. Es el modo inicial al cambiar a vertical o cuadrado. Usa **Pan/Crop** en un clip para ajustar la posición del sujeto.
- **Ajustar** mantiene visible la imagen completa. Las zonas sin cubrir muestran las pistas inferiores o se ven negras.

Pulsa **Ctrl + M** para ver el fotograma del cursor y elegir un formato de exportación. Los cambios de formato y encuadre en este diálogo se aplican solo a la exportación.

| Salida | Dimensiones | Fotogramas por segundo |
| --- | --- | --- |
| MP4 vertical para Shorts | 1080 × 1920 o 2160 × 3840 | 30 o 60 fps con 1080 de ancho, 60 fps con 2160 de ancho |
| MP4 cuadrado | 1080 × 1080 o 2160 × 2160 | 30 o 60 fps con 1080 de ancho, 60 fps con 2160 de ancho |
| Portada de álbum PNG | 3000 × 3000 | Un fotograma en la posición del cursor |
| MP4 horizontal | 1920 × 1080 o 3840 × 2160 | 30 o 60 fps a 1080p, 60 fps a 2160p |

Para crear una portada, coloca el cursor sobre la imagen deseada, elige **Portada · 1:1** y guarda el PNG. La exportación usa los medios originales. Ampliar una fuente pequeña no recupera el detalle perdido.

![Vista previa de exportación vertical y controles de encuadre](docs/shorts-0.7.0.png)

## Secuencias de fotos y timelapse

1. Reúne las fotos en una carpeta y coloca el cursor donde quieres que empiece el timelapse.
2. Elige **Archivo → Importar secuencia de fotos…**, selecciona la carpeta e indica cuántos fotogramas dura cada foto. Nevada ordena los nombres por número (`foto1`, `foto2`, `foto10`) y coloca las fotos seguidas en una pista de vídeo nueva. **Ctrl + Z** deshace toda la importación.
3. Usa **1** fotograma por foto para la duración mínima. A 60 fps, 600 fotos hacen un timelapse de 10 segundos. Exporta a los mismos fps del proyecto si quieres conservar todas las fotos de una secuencia de un fotograma por imagen.

La duración se usa también para las fotos que añadas después. Cámbiala desde **Opciones → Duración de las fotos nuevas…**. Los clips que ya están en la línea de tiempo conservan su duración.

## Edición multicámara

1. Alinea dos o tres tomas en pistas de vídeo distintas. Usa los controles de las pistas de audio para preparar la mezcla que quieres escuchar.
2. Mantén **Ctrl** y haz clic en cada clip de vídeo. Elige **Edición → Edición multicámara…** o pulsa **Multicámara** en la barra de herramientas. Los números de cámara siguen el orden de las pistas, de arriba abajo.
3. Usa **Espacio** para reproducir o pausar. Pulsa **1**, **2** o **3**, o haz clic en la vista de una cámara para cortar en el fotograma actual. Usa el deslizador para revisar los cortes o cambiar de cámara en un fotograma concreto.
4. Elige **Aplicar cortes** para conservar la cámara elegida en cada punto del tramo común. Se usa la cámara 1 al principio salvo que elijas otra. Nevada crea clips de vídeo normales que puedes recortar en la línea de tiempo. Se conservan los clips de audio y el vídeo fuera del tramo común. **Ctrl+Z** restaura las tomas originales.

## Cambios en 0.6.0

**Pan/Crop** permite reencuadrar un vídeo o una imagen fija y animar el encuadre. Haz clic en el icono de recorte cerca de la esquina inferior derecha del clip o elige **Pan/Crop…** en su menú contextual. El diálogo muestra solo el clip seleccionado. Aplica la edición para verlo sobre las demás pistas.

![Pan/Crop con zoom, posición, recorte de bordes y controles de fotogramas clave](docs/pan-crop-0.6.0.png)

### Animar un zoom

Mantén **Ctrl** y arrastra la imagen hacia los lados dentro de **Pan/Crop** para girarla alrededor de su centro. Arrastra a la derecha para girar en sentido horario o a la izquierda para girar en sentido antihorario. Usa **Rotación** para introducir un ángulo exacto. Usa una clave para un ángulo fijo o pon ángulos distintos en varios puntos para animar el giro.

1. Mueve el deslizador del diálogo al primer fotograma y pulsa **Añadir clave** para conservar el encuadre inicial.
2. Avanza a otro fotograma. Usa la rueda para hacer zoom y arrastra la imagen para colocarla. Al cambiar un valor se crea o actualiza una clave en la posición del deslizador.
3. Desplázate entre ambos fotogramas para comprobar la interpolación lineal. Puedes elegir un tiempo en el desplegable para volver a una clave. **Eliminar clave** borra esa clave y **Restablecer todo** elimina toda la animación.
4. Elige **Aplicar** para guardar la edición en un solo paso de deshacer o **Cancelar** para descartarla.

Una sola clave fija el encuadre. Fuera del intervalo animado se mantiene el valor de la clave más cercana. Las claves siguen alineadas con el material de origen al dividir o recortar clips. El zoom va del 10 % al 800 %. X e Y son porcentajes del cuadro de salida. Puedes recortar hasta un 49 % de la fuente por cada borde. Las zonas recortadas muestran las pistas inferiores o se ven negras.

Los fotogramas transformados pasan por composición por software antes de codificarse, lo que puede ralentizar la exportación a 4K. Los clips de cuadro completo sin modificar conservan las rutas optimizadas.

## Cambios en 0.5.0

- **Volumen y opacidad por clip.** Arrastra hacia abajo la línea dorada del audio o la azul del vídeo para bajar el nivel, y hacia arriba para recuperarlo. El indicador de audio también muestra el cambio en decibelios. El vídeo y el audio enlazados mantienen el vínculo y admiten niveles independientes.
- **Ajustes precisos.** Haz clic derecho en un clip para introducir un porcentaje de 0 a 100 o restablecer su nivel. También funciona en clips demasiado estrechos para mostrar la línea. Cada arrastre añade un paso de deshacer.
- La línea de tiempo se actualiza al arrastrar. Suelta el ratón para aplicar el nivel a la vista previa y a la exportación. Los niveles se guardan en el proyecto y se combinan con los fundidos.

## Cambios en 0.4.2

Haz clic en el vídeo o en el audio de un clip enlazado y pulsa **U**. Queda seleccionada la parte pulsada y puedes moverla o borrarla de forma independiente. Los demás clips mantienen sus vínculos. Si hay varios clips seleccionados, **U** actúa sobre la última parte pulsada. Con la selección vacía o después de pulsar solo **Ctrl + A**, los vínculos se conservan. Usa **Ctrl + Z** justo después de **U** para restaurar el vínculo.

## Novedades en 0.4.1

- **Prioridad de las pistas.** Arrastra una cabecera de pista hacia arriba o abajo. Una línea azul indica el destino. Mantén el puntero cerca de los bordes superior e inferior de la línea de tiempo para desplazarte. Las pistas de vídeo superiores aparecen delante de las inferiores tanto en la vista previa como en la exportación. Reordenar pistas de audio conserva la mezcla.
- **Colores de pista.** Nevada asigna un color inicial a cada pista. Haz clic derecho en la cabecera y elige **Color de pista…** para cambiarlo. Haz clic derecho en un clip enlazado y elige **Igualar color de pistas enlazadas** para aplicar su color a las pistas de audio o vídeo enlazadas. Los colores siguen a las pistas al reordenarlas y se guardan en el proyecto.
- **Menú de pista.** Haz clic derecho en la cabecera o el carril de una pista para añadir pistas de vídeo o audio, cambiarles el nombre, moverlas, silenciarlas, activar el modo solo o eliminar la pista seleccionada. Eliminar una pista quita sus clips de la línea de tiempo. **Ctrl + Z** los restaura.
- **Miniaturas en la línea de tiempo.** Caben aproximadamente el doble de miniaturas en el mismo ancho. Nevada carga primero la zona visible y prepara imágenes a ambos lados. Puede aparecer brevemente un fotograma cercano de la caché mientras se carga el solicitado.

## Cambios en 0.4.0

- **Añade pistas** con **+ Vídeo** o **+ Audio** en la barra de herramientas. Las nuevas pistas de vídeo aparecen arriba y las de audio abajo. La línea de tiempo se desplaza a la pista nueva.
- **Mueve clips entre pistas** arrastrando el cuerpo de un clip a otra pista del mismo tipo. El audio y el vídeo enlazados se mueven juntos en el tiempo. Al subir o bajar el vídeo, el audio permanece en su pista. **Ctrl + Z** deshace todo el arrastre.
- **Navega por la línea de tiempo** con miniaturas en segundo plano, zoom animado centrado en el puntero y arrastre con el botón central. Usa la rueda sobre las cabeceras para desplazarte verticalmente.
- **Elige la calidad de la vista previa** encima del monitor. Auto se ajusta al panel hasta 540p. Los modos fijos ofrecen 360p, 540p, 720p y 1080p. El contador de FPS mide cuántos fotogramas nuevos se muestran cada segundo durante la reproducción.
- **Recupera trabajo sin guardar** tras un cierre inesperado. Nevada escribe un archivo de recuperación separado cada 30 segundos si el montaje ha cambiado.

### Editar material 4K

Deja **Proxies 4K** activado para generar copias H.264 más ligeras en segundo plano. Nevada procesa una fuente cada vez y fija el lado más largo en 960 píxeles. La barra de estado indica el progreso. Puedes editar con los originales desde el primer momento. Si un proxy termina durante la reproducción, pausa para empezar a usarlo.

Auto, 360p y 540p usan los proxies disponibles. Selecciona 720p o 1080p para inspeccionar los originales. El audio y la exportación final siempre usan los archivos de origen.

La caché está en `data/proxies/`, junto a `Nevada.exe`. Cada proxy tiene un límite de unos 768 MB. Nevada omite la generación si la unidad tiene menos de 1 GiB libre y usa el original si no puede crear el proxy. Los proxies guardados se pueden reutilizar entre sesiones. Para recuperar espacio, cierra Nevada y elimina los MP4 generados en esa carpeta.

### Recuperar un proyecto

Cuando Nevada no encuentra un archivo de origen, elige **Buscar en carpeta…** y selecciona su nueva ubicación. Nevada busca los nombres que faltan en esa carpeta y sus subcarpetas. Usa **Elegir archivo…** si lo has renombrado o si varios archivos comparten el mismo nombre. Guarda el proyecto para conservar las rutas actualizadas.

Tras un cierre inesperado, acepta el aviso de recuperación o elige **Archivo → Recuperar autoguardado…**. El montaje recuperado se abre como proyecto sin guardar, con el cursor restaurado. Usa **Ctrl + S** para elegir un destino. **Archivo → Crear copia de recuperación** actualiza de inmediato el archivo de recuperación de la sesión.

Los archivos de recuperación están en `data/recovery/` junto al ejecutable. Guardar o descartar voluntariamente el proyecto elimina la copia de la sesión actual. Una copia recuperada tras un cierre inesperado se conserva con el prefijo `restored-`. Mantén disponibles los medios originales.

## Cambios en 0.3.1

- Nevada decodifica en paralelo las pistas de vídeo solapadas, prepara la siguiente fuente con antelación y limita la vista previa en modo Auto a 960 × 540. La exportación usa los medios originales.
- Las fuentes NV12 compatibles que ocupan todo el cuadro pueden mezclarse directamente en el búfer del codificador de hardware. Los demás formatos pasan por el compositor general.
- La selección de fotogramas sigue las marcas de tiempo de la fuente. **Opciones → Suavizar huecos de vídeo de 50–65 fps** mezcla fotogramas vecinos en huecos de 30 a 90 ms de material compatible de 8 bits. En fuentes con una media de 50 a menos de 59 fps, también mezcla las muestras que caen entre dos fotogramas capturados para reducir las repeticiones. El suavizado empieza desactivado en proyectos nuevos y en archivos antiguos sin preferencia guardada. Los proyectos con una preferencia guardada la conservan.
- El diálogo de exportación muestra la velocidad de procesamiento. Aunque el render procese menos de 60 fotogramas por segundo, el archivo exportado puede tener 60 fps.

## Cambios en 0.3.0

- Los **fundidos cruzados automáticos** mezclan la imagen y el sonido cuando dos clips consecutivos se solapan parcialmente en la misma pista. Una X marca la transición. Arrastra el segundo clip para ajustar la duración.
- Los **proyectos antiguos** se abren con los fundidos cruzados automáticos desactivados. Los proyectos nuevos los tienen activados. Pulsa **Ctrl + Mayús + X** para cambiar el ajuste y guarda el proyecto para conservarlo.
- La **información de versión** aparece en la barra de título y en **Ayuda → Acerca de Nevada**. El diálogo también indica las versiones de Qt y FFmpeg.

## Tu primera edición

1. Abre `build/Release/bin/Nevada.exe`. Mantén las DLL y las subcarpetas junto al ejecutable. Si falta, consulta [Compilar desde el código fuente](#compilar-desde-el-código-fuente).
2. Arrastra un vídeo a la línea de tiempo. También puedes pulsar **Importar…** y hacer doble clic en una miniatura para insertar el clip en el cursor.
3. Pulsa **Espacio** para reproducir. Pulsa **Intro** para pausar en el fotograma actual. Pulsa **S** para dividir el clip y arrastra un segmento para moverlo.
4. Arrastra un borde lateral para recortar el material o recuperarlo. Los bordes alineados de un grupo se mueven juntos. Mantén **Mayús** mientras recortas para omitir el ajuste, o activa **Ignorar grupos** para editar un clip de forma independiente.
5. Arrastra un tirador de una esquina superior para fundir la imagen o el sonido de forma independiente. Para mezclar dos tomas, arrastra el inicio de la segunda sobre el final de la primera.
6. Pulsa **Ctrl + S** para guardar el proyecto y **Ctrl + M** para elegir el formato de exportación, el codificador, la tasa de vídeo y el archivo de salida.

Para insertar en una pista nueva, suelta el medio debajo de las pistas existentes o mantén **Mayús** al soltarlo en cualquier punto de la línea de tiempo. También puedes hacer clic derecho sobre un medio en **Medios del proyecto** y elegir **Insertar en pista nueva** para colocarlo en el cursor. Un vídeo con audio crea dos clips enlazados en pistas nuevas.

Un proyecto `.nevada` guarda referencias a los medios originales. Ábrelo con **Ctrl + O** o usa **Abrir con** en el Explorador de Windows y selecciona el `Nevada.exe` actual. Si un archivo de origen se ha movido, indica su nueva ubicación cuando se te pida y guarda el proyecto para conservar la ruta. Nevada no abre proyectos `.veg` de VEGAS.

## Controles de teclado y ratón

| Acción | Control |
| --- | --- |
| Nuevo, abrir, guardar y guardar como | Ctrl + N, Ctrl + O, Ctrl + S, Ctrl + Mayús + S |
| Importar medios, exportar MP4 o PNG | Ctrl + Mayús + I, Ctrl + M |
| Reproducir o detener y volver al punto de inicio | Espacio o F12 |
| Reproducir o pausar en el mismo sitio | Intro |
| Retroceder, pausar, avanzar | J, K, L. Repite J o L para aumentar la velocidad |
| Avanzar o retroceder un fotograma, saltar a un corte o marcador | Izquierda / Derecha, Ctrl + Izquierda / Derecha |
| Ir al inicio o al final | Ctrl + Inicio / Fin |
| Dividir, eliminar, añadir un marcador | S, Supr, M |
| Agrupar los clips seleccionados | G |
| Desvincular el clip activo de su grupo | U |
| Ignorar grupos en toda la línea de tiempo conservando los vínculos | Ctrl + Mayús + U |
| Recortar el inicio o final hasta el cursor | Alt + [ o Alt + ] |
| Mover el cursor y recorrer la vista previa | Arrastre de la línea del cursor, o clic o arrastre en la regla |
| Seleccionar un intervalo, recortar los clips seleccionados al intervalo | Mayús + arrastre en la regla, Ctrl + T |
| Reordenar una pista, abrir sus opciones | Arrastre en la cabecera, clic derecho en el carril |
| Añadir pista de audio o vídeo | Ctrl + Q, Ctrl + Mayús + Q |
| Activar o desactivar bucle, ajuste y Ripple | Q, F8, Ctrl + L |
| Desplazarse en horizontal o vertical | Arrastre con botón central, rueda sobre las cabeceras |
| Activar o desactivar los fundidos cruzados automáticos | Ctrl + Mayús + X |
| Zoom, desplazamiento horizontal, desplazamiento vertical de pistas | Rueda, Mayús + rueda, Ctrl + rueda |
| Deshacer, rehacer | Ctrl + Z, Ctrl + Y |

Los botones **M** y **S** de la cabecera sirven para silenciar la pista o activar el modo solo. Las formas de onda se calculan en segundo plano y se comparten entre los clips con la misma fuente.

## Exportación y compatibilidad de hardware

Elige **Añadir a la cola…** en el diálogo de exportación para guardar un trabajo con su destino, formato, encuadre y selección de tiempo o fotograma de portada. Puedes cerrar el diálogo, seleccionar otro tramo o mover el cursor y añadir otro trabajo. Abre **Archivo → Cola de exportación…** y pulsa **Iniciar cola** para exportarlos en orden. La cola está disponible mientras Nevada está abierto. Al cancelar, los trabajos pendientes siguen en la cola. Elige un nombre de archivo nuevo para cada trabajo.

Los proyectos nuevos empiezan a 1080p60. Los MP4 admiten audio AAC estéreo opcional. Para exportar solo una parte, mantén **Mayús** y arrastra sobre la regla. Después activa **Solo la selección de tiempo** al exportar.

El diálogo de exportación ofrece **Calidad habitual** y **Rápido**. El perfil rápido usa un ajuste de codificación más veloz con las dimensiones, los fotogramas por segundo y la tasa de vídeo elegidos. Puede conservar menos detalle a la misma tasa. Para un archivo que vas a reproducir en local, desactiva **Preparar MP4 para reproducir antes de terminar la descarga** si quieres evitar la pasada que mueve el índice al comienzo.

Durante la exportación, Nevada muestra el tiempo transcurrido, la estimación del tiempo restante, la velocidad de procesamiento y la etapa final de escritura del MP4. El uso de CPU indica la parte de la capacidad total que ocupa Nevada. El uso de GPU corresponde al motor disponible más activo para el proceso de Nevada. La codificación y la decodificación se muestran por separado cuando Windows ofrece esos datos. La estimación usa la velocidad reciente y puede variar con la complejidad del montaje.

Un marcador naranja y el código de tiempo indican el último fotograma procesado. **Solape** aparece cuando el compositor usa varias capas visibles de vídeo. Un clip opaco que ocupa todo el cuadro puede tapar otros clips del mismo instante y contar como una sola capa. **Composición en CPU** identifica los fotogramas que pasan por el compositor general, aunque el archivo se codifique por hardware.

El compositor general prepara hasta tres capas de vídeo en paralelo durante la exportación y las dibuja en el orden de las pistas. Esto puede acelerar los montajes con capas visibles superpuestas y Pan/Crop. En una prueba de tres segundos a 4K60 con tres capas HEVC y dos transformaciones de Pan/Crop, la referencia fue de 20,7 segundos. Dos pasadas con el cambio tardaron 13,3 y 19,5 segundos en una RTX 4070 con los mismos ajustes de H.264 NVENC. Los MP4 resultaron idénticos byte a byte.

En las exportaciones de tamaño UHD, el compositor también reparte la conversión final de RGB a YUV entre cuatro hilos. En otra comparación sobre el mismo tramo de tres segundos a 4K60 con H.264 NVENC, el render tardó 19,0–20,2 segundos antes del cambio y 15,4–16,9 segundos después. Los MP4 de esas pasadas fueron idénticos byte a byte.

| Codificador | Estado actual |
| --- | --- |
| NVIDIA NVENC | Exportación H.264 probada a 4K60 en una GeForce RTX 4070 |
| AMD AMF | Disponible cuando se detecta |
| Intel Quick Sync | Disponible cuando se detecta. Prueba en hardware pendiente |
| CPU | Usa OpenH264 para codificar H.264 en la descarga portátil. x264 está disponible si la compilación de FFmpeg lo incluye. |

El diálogo de exportación comprueba los codificadores por hardware a 1080p. La compatibilidad con 4K depende de la GPU, el controlador y el códec. Los fotogramas por segundo elegidos corresponden al vídeo de salida. La velocidad de exportación depende del material de origen y del montaje.

## Compilar desde el código fuente

Cierra Nevada antes de volver a compilar. La compilación de Windows usa herramientas portátiles en `deps/`, que se excluye de Git. Para ejecutar el script desde un clon nuevo, hacen falta estas carpetas.

| Carpeta | Archivos necesarios |
| --- | --- |
| `deps/cmake/bin` | CMake 3.16 o posterior |
| `deps/ninja` | Ejecutable de Ninja |
| `deps/mingw810_64/bin` | MinGW-w64 GCC 8.1 y DLL de ejecución |
| `deps/Qt/5.15.2/mingw81_64` | Qt Core, Gui, Widgets, Concurrent y complementos de plataforma de Windows |
| `deps/ffmpeg` | FFmpeg 8 compartido con cabeceras, DLL de ejecución, bibliotecas de importación de MinGW, ffmpeg y ffprobe |

Ejecuta este comando en PowerShell desde la raíz del proyecto.

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\build.ps1 -Run
```

Quita `-Run` para compilar sin abrir el programa. El script coloca la compilación en `build/Release` y los archivos temporales en `build/tmp`.

La descarga portátil usa la compilación de FFmpeg indicada en [Software de terceros](THIRD_PARTY.md). Extrae el archivo de FFmpeg en una carpeta y pásasela a `build.ps1 -FFmpegRoot <folder> -BuildFolder ReleaseLGPL`. Usa una carpeta de compilación independiente al cambiar de variante de FFmpeg. Los archivos necesarios para ejecutar Nevada quedan en `build/ReleaseLGPL/bin`.

## Licencia

Nevada se distribuye bajo la Licencia Pública General de GNU, versión 3 o posterior (GPL-3.0-or-later). Consulta [LICENSE](LICENSE) y [Software de terceros](THIRD_PARTY.md).

## Ejecutar la prueba básica

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\test.ps1
```

La prueba genera un segundo de vídeo 4K60 y audio sintéticos, verifica el proxy, recupera un autoguardado y captura la ventana del editor. Comprueba la creación y el movimiento de pistas, los recortes enlazados, los fundidos, la división, la opción de deshacer, los fundidos cruzados y la serialización del proyecto. Después exporta y decodifica el MP4 y comprueba su resolución, cadencia, número de fotogramas y pista AAC. También comprueba las claves de Pan/Crop al dividir un clip y revisa muestras de la vista previa y del MP4 decodificado para verificar el encuadre. Exporta los seis formatos verticales y cuadrados de vídeo y comprueba el tamaño del PNG cuadrado. Los resultados se guardan en una carpeta nueva dentro de `build/`.

El codificador predeterminado es `h264_nvenc`. Añade `-Encoder libx264` para codificar por CPU o `-Encoder h264_amf` para AMD.

## Medir el rendimiento de un solape

Para medir un proyecto a 60 fps, sustituye las rutas y el tiempo de inicio del ejemplo. El último argumento indica la duración de la muestra en segundos. Usa un nombre de MP4 nuevo en cada prueba.

```powershell
Start-Process -FilePath .\build\Release\bin\Nevada.exe -ArgumentList '--benchmark "projects\example.nevada" 25 "build\sample.mp4" 3' -Wait -RedirectStandardError .\build\benchmark.log
Get-Content .\build\benchmark.log
```

La prueba mide el salto inicial, la composición a 960 × 540, los fotogramas de reproducción entregados al bucle de eventos de Qt con el audio silenciado y la exportación 4K60 H.264 con NVENC. La medición excluye la frecuencia de refresco física de la pantalla. La exportación requiere NVENC.

Nevada 0.8.2 prepara hasta tres capas en paralelo durante la reproducción. En dos pasadas de un tramo de tres segundos con tres clips HEVC 4K y dos transformaciones de Pan/Crop, la vista previa a 960 × 540 entregó 165 y 180 de los 180 fotogramas. La referencia con reproducción en serie entregó 92 y 103. Las exportaciones fueron idénticas byte a byte.

Usa `--benchmark-render "projects\example.nevada" 0 "build\sample.mp4" 15 normal` para medir solo la exportación y registrar muestras de uso de CPU y GPU. El registro indica el tiempo dedicado a preparar fotogramas, convertir el color de salida, codificar y escribir vídeo, y procesar el audio. También desglosa la composición RGB general. Los tiempos por capa pueden solaparse entre hilos. Elige `fast` para medir el perfil rápido o `no-faststart` para medir la codificación habitual sin recolocar el índice del MP4 al terminar la exportación. Usa un nombre nuevo para el archivo de salida en cada prueba.

## Limitaciones actuales

- El editor implementa parte de los atajos de VEGAS. Los atajos personalizables y el panel de efectos siguen pendientes.
- Los fundidos cruzados automáticos cubren solapes parciales entre clips vecinos. Si un clip queda completamente dentro de otro, no se genera un fundido cruzado.
- El audio de la vista previa se reproduce solo a velocidad normal. Las importaciones grandes pueden pausar la interfaz mientras se generan las miniaturas.
- La prueba básica comprueba exportaciones cortas. Siguen pendientes las pruebas de rendimiento en proyectos largos y con reproducción 4K sostenida.
