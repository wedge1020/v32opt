# v32opt — Optimizador de Ensamblador para Vircon32

[Versión en inglés / in English](README.md) | [Versión en francés / en français](README.fr.md)

`v32opt` es un optimizador de ensamblador modular y de múltiples pasadas,
escrito en C, dirigido específicamente a la consola de fantasía
**Vircon32**. Toma el ensamblador en bruto producido por un compilador para
Vircon32 (C; C++ a través de `v32c++`; y Lua mediante `v32lua`),
ensamblador escrito a mano o (con cuidado, véase más abajo) CARTs de
Vircon32 desensamblados, y aplica optimizaciones iterativas locales,
estructurales, de flujo de datos y de promoción a registros para reducir
el tamaño del código, ver en acción cada uno de los pasos de la cadena de
construcción y mejorar la eficiencia de ejecución.

> **Nota sobre la arquitectura de Vircon32:** En la CPU de Vircon32,
> **todas las instrucciones se ejecutan en exactamente 1 ciclo**, y **no
> existen indicadores (flags) de CPU que reaccionen a las instrucciones**
> (como Carry, Zero u Overflow). Las instrucciones de comparación
> destructivas (p. ej., `IEQ`, `INE`) sobrescriben directamente el registro
> de destino con `1` (verdadero) o `0` (falso), que los saltos condicionales
> (`JT`, `JF`) evalúan directamente. Aunque muchas simplificaciones
> algebraicas son neutras en ciclos debido a este modelo de tiempos plano,
> `v32opt` las aplica de forma agresiva para reducir el tamaño total del
> binario, disminuir la presión sobre los registros, eliminar cuellos de
> botella de memoria e imponer un ensamblador limpio e idiomático.


## Colaboración con IA

Esta herramienta se desarrolló en estrecha colaboración con IA. Dudo en
llamarla "vibe-coded", ya que tengo algo de conocimiento y experiencia con
lo básico (del ensamblador, de la optimización de código). Pero,
ciertamente, no habría alcanzado este nivel de funcionalidad en tan poco
tiempo si la IA no hubiera participado activamente. Siento que asumí más
bien un papel de "jefe de proyecto": marcando la dirección, resolviendo
problemas y depurando donde hacía falta.

Aunque quizá no conozca cada rincón del código tan bien como si lo
hubiera escrito enteramente yo mismo, sí aprecio la ventaja que ofrece
para crear nuevas herramientas que puedo usar en el aula, compartir con la
comunidad y hacer realidad las ideas con mayor rapidez.

Sé que esto puede rozar o cruzar una línea de dudosa ambigüedad o
aceptabilidad para algunos. Pero, siendo una herramienta de nicho en un
entorno de nicho, que sea igual de fácil de ignorar.

---

## Tabla de Contenidos

1. [Instrucciones de Compilación](#instrucciones-de-compilación)
2. [Integración en el proceso de construcción del CART](#integración-en-el-proceso-de-construcción-del-cart)
3. [Lenguajes de Origen: C, C++, Lua y Ensamblador](#lenguajes-de-origen-c-c-lua-y-ensamblador)
4. [Uso y Niveles de Optimización](#uso-y-niveles-de-optimización)
5. [Fase 1: Optimizaciones Locales de Mirilla (-O1)](#fase-1-optimizaciones-locales-de-mirilla--o1)
6. [Fase 2: Flujo de Datos Global y Código Muerto (-O2)](#fase-2-flujo-de-datos-global-y-código-muerto--o2)
7. [Fase 3: Inserción en Línea y Optimización de Bucles (-O3)](#fase-3-inserción-en-línea-y-optimización-de-bucles--o3)
8. [Promoción de Memoria a Registros (-O2)](#promoción-de-memoria-a-registros--o2)
9. [Visualización del CFG](#visualización-del-cfg)
10. [Salvaguardas de Seguridad y Corrección](#salvaguardas-de-seguridad-y-corrección)
11. [Opciones de Diagnóstico y Depuración](#opciones-de-diagnóstico-y-depuración)
12. [Publicación de versiones (sellado de versión)](#publicación-de-versiones-sellado-de-versión)

Véase también **[USAGE.md](USAGE.md)** (en inglés): una guía en lenguaje llano para
elegir un nivel, comprobar el resultado, ajustar, perfilar y medir.

---

## Instrucciones de Compilación

`v32opt` está escrito en C estándar y está diseñado para compilarse
fácilmente en cualquier plataforma con un compilador de C moderno (`gcc` o
`clang`). Las cabeceras del proyecto están en `inc/` (separadas por
función: `v32opt.h` es la cabecera general, con `asm.h`, `peephole.h`,
`dataflow.h`, `inline.h`, `stack.h` y `promote.h` detrás de ella); los
fuentes están en `src/` y `src/peephole/`.

Hay dos formas independientes de compilarlo: el `Makefile` base (la
compilación habitual de desarrollo) y CMake (una compilación fuera del
árbol de fuentes con soporte de instalación en el sistema y de
empaquetado, inspirada en la configuración de CMake de las propias DevTools
de Vircon32). Nunca comparten productos de compilación, por lo que ambas
pueden usarse a la vez.

### Con Make (Linux / macOS / MSYS2)

```bash
# Compila el binario (se escribe en bin/v32opt; bin/v32opt.exe en Windows)
$ make

# Instala en tu directorio bin personal (~/bin/bin.<arch> si existe,
# si no ~/bin), con los scripts auxiliares v32prof.py y v32srcmark.py al
# lado; "make uninstall" los vuelve a quitar
$ make install

# O instala en todo el sistema: v32opt y los scripts auxiliares en
# /usr/local/bin y la página de manual en /usr/local/share/man/man1
# (PREFIX=... cambia la raíz; se respeta DESTDIR=... para preparar
# paquetes). "sudo make sysuninstall" los quita todos.
$ sudo make sysinstall

# ...con la página de manual en español (es) o francés (fr) en lugar de
# la inglesa
$ sudo make sysinstall DEST_LANG=es

# Ejecuta la batería de pruebas unitarias (necesita las DevTools de
# Vircon32 -- assemble, packrom -- en tu PATH; la prueba primes necesita
# además v32lua)
$ make tests

# Limpia los productos de compilación ("make distclean" también elimina un
# directorio build/ de CMake)
$ make clean
```

### Con CMake (Linux / macOS / Windows)

CMake compila fuera del árbol de fuentes, en un directorio `build/` (se
rechaza un `cmake .` dentro del árbol, ya que sobrescribiría el `Makefile`
base):

```bash
$ mkdir build && cd build
$ cmake ..                    # compilación Release por defecto
$ cmake --build .
$ ctest                       # pruebas rápidas (no necesitan herramientas de Vircon32)
$ sudo cmake --install .      # véanse las ubicaciones de instalación abajo
```

| Plataforma | Ejecutable `v32opt` | Página de manual / documentación |
| --- | --- | --- |
| Linux, macOS (y otros Unix) | `/usr/local/bin/v32opt` | `/usr/local/share/man/man1/v32opt.1` |
| Windows (MSYS2 UCRT64) | `<Program Files>\Vircon32\v32tools\v32opt.exe` | `<Program Files>\Vircon32\v32tools\docs\v32opt\` (`README.md`, `v32opt.1`) |

En Windows, el optimizador se instala dentro del árbol de instalación
predeterminado de Vircon32, en un directorio `v32tools/`, así que asegúrate
de añadir la entrada correspondiente al `PATH`. Como con las DevTools,
compílalo con MSYS2 + MinGW-w64 (Visual C++ no tiene `getopt_long`); desde
una consola MSYS2 UCRT64:

```bash
$ mkdir build && cd build
$ cmake -G "MSYS Makefiles" ..
$ make
$ cmake --install .           # desde un shell con privilegios, para Program Files
```

Otros ajustes útiles:

```bash
$ cmake -DCMAKE_INSTALL_PREFIX=$HOME/.local ..   # instalar en otro lugar
$ cmake --install . --prefix /opt/v32opt         # ...o elegirlo al instalar
$ cmake --build . --target uninstall             # deshacer la última instalación
$ cmake -DDEST_LANG=fr ..                        # documentación en francés (fr) o español (es)
$ cpack                                          # .tar.gz (+ .deb/.rpm en Linux, .zip en Windows)
```

Las variables de caché `V32OPT_INSTALL_BINDIR`, `V32OPT_INSTALL_MANDIR` y
`V32OPT_INSTALL_DOCDIR` cambian cada destino por separado (relativos al
prefijo).

### Compilación directa

También puedes compilar el código modular directamente con GCC o Clang
(las cabeceras están en `inc/`, y las pasadas de mirilla en su propio
subdirectorio):

```bash
# Compila todos los fuentes con la optimización activada
$ gcc -O2 -Wall -Wextra -Iinc src/*.c src/peephole/*.c -o v32opt

# Comprueba la compilación (ejecutarlo sin argumentos muestra la
# información de uso)

$ ./v32opt
```

Hay una referencia completa de la línea de comandos en forma de página de
manual de unix en `man/v32opt.1` (puedes verla con `man ./man/v32opt.1`).

### Idiomas de la documentación

Este README y la página de manual están disponibles en inglés, español y
francés: `README.md` / `README.es.md` / `README.fr.md`, y `man/v32opt.1` /
`man/v32opt.es.1` / `man/v32opt.fr.1` (`man ./man/v32opt.es.1` para leer
una sin instalarla). Ambas compilaciones instalan por defecto la página de
manual en inglés; `DEST_LANG=es` o `DEST_LANG=fr` (`make sysinstall
DEST_LANG=es`, `cmake -DDEST_LANG=es ..`) instala esa traducción en su
lugar, con el nombre simple `v32opt.1`, de modo que `man v32opt` la
muestra directamente. Donde CMake instala también el README (Windows), el
traducido se instala como `README.md`.

### Binarios precompilados

El flujo de trabajo de GitHub Actions `Generate Global Binaries`
(`.github/workflows/release-builds.yml`, que se lanza a mano desde la
pestaña Actions) compila binarios comprimidos en zip para Linux (x86_64,
arm64, Raspberry Pi armv7/armv8), macOS (x86_64, arm64) y Windows (x86_64,
arm64), además de -- como extras opcionales que nunca retrasan una
publicación -- OpenBSD (x86_64, arm64) y Haiku (x86_64). Cada zip contiene
el binario, los README y las páginas de manual. Antes de compilar, el
flujo comprueba que las páginas de manual llevan la versión actual (véase
[Publicación de versiones](#publicación-de-versiones-sellado-de-versión));
las compilaciones nativas pasan una prueba rápida (`--version` y
`testing/long-lines/run.sh`).

**Zips de publicación en tu propio ordenador.** `make release-build` crea el zip de publicación de este sistema, lo
prueba y lo deja en `build/dist/`, como el flujo de trabajo de publicación; `make release-upload` lo añade a la
versión publicada en GitHub, con su suma de comprobación (pregunta antes, y necesita `gh`). Sirve para cuando GitHub
no tiene un Mac libre: los zips de macOS del flujo de trabajo son opcionales. En un Mac, `MAC_ARCH=x86_64` o `arm64`
crea el del otro tipo. `make archive` también copia estos zips a `../`.

Una ejecución de tipo `release` reúne los zip, junto con un
`SHA256SUMS.txt`, en una publicación (release) de GitHub `v<VERSIÓN>`,
cuyo texto es `.github/release-notes.md` (`@VERSION@` se sustituye por la
versión). La publicación es un **borrador** hasta que se pulsa «Publish
release» en la página Releases; marca `publish_release` al lanzar la
ejecución para publicarla de inmediato. Una versión `-dev` se marca como
preliminar (pre-release). Repetir la ejecución para la misma versión
actualiza esa publicación.

---

## Integración en el proceso de construcción del CART

La secuencia habitual para construir un CART de Vircon32 consta de los
siguientes pasos (si escribes en ensamblador puedes empezar en el paso 2):

### escribir/editar el código fuente

Actualmente Vircon32 ofrece un compilador de C (considerado estable y el
lenguaje principal de desarrollo en la plataforma) a través de su
conjunto de herramientas `DevTools`. También existen (en desarrollo)
compiladores de terceros para Lua (`v32lua`) y C++ (`v32c++`, que traduce
C++ a C para el compilador de C de Vircon32).

### compilar el código fuente

Cada compilador traduce el código y la sintaxis de su lenguaje de alto
nivel a ensamblador de Vircon32. Es este ensamblador lo que necesitas
antes de poder continuar con la optimización mediante `v32opt`.

```bash
# compila un programa en C con el compilador de C de Vircon32
$ compile -o game.asm game.c

# compila un programa en lua con el compilador v32lua
$ v32lua -o game.asm game.lua

# compila un programa en C++: v32c++ genera C, que luego compila el compilador de C
$ v32c++ -o game.c game.cpp
$ compile -o game.asm game.c
```

Qué modo `-L` usar (y qué vigilar) depende de dónde proviene el
ensamblador -- véase [Lenguajes de
Origen](#lenguajes-de-origen-c-c-lua-y-ensamblador).

Si estás escribiendo un programa de Vircon32 DIRECTAMENTE en lenguaje
ensamblador, puedes pasar directamente al siguiente paso (optimizar).

Si quieres intentar optimizar un CART binario de Vircon32 ya empaquetado
(quizá no tengas acceso al código fuente para construirlo desde cero),
puedes usar las órdenes `unpackrom` y `disassemble` que proporcionan las
`DevTools` de Vircon32 para obtener el ensamblador desensamblado de
cualquier CART -- pero lee primero la advertencia sobre el desensamblado
en [Lenguajes de Origen](#lenguajes-de-origen-c-c-lua-y-ensamblador): la
mayoría de las optimizaciones rompen los programas desensamblados.

Comprueba que tienes el archivo `game.asm` resultante (y, si te interesa
anotar el ahorro de espacio que se puede conseguir con la optimización,
toma nota del tamaño total del archivo de ensamblador).

### optimizar: pasa tu archivo de ensamblador por v32opt

Con un archivo de ensamblador en la mano, pásalo por `v32opt` aplicando
la combinación de optimizaciones que desees.

Se recomienda probar varias ejecuciones, con distintas optimizaciones,
para encontrar el "punto óptimo" deseado (la mayor mejora de rendimiento o
ahorro de espacio sin que nada se rompa). A veces tendrás suerte y podrás
aplicar todas las optimizaciones y simplemente funcionará. Otras veces
tendrás que dar marcha atrás, aislar la optimización u optimizaciones
problemáticas y excluirlas.

Para empezar, prueba tu archivo de ensamblador con `-O1`, creando un nuevo
archivo de ensamblador `gameOpt.asm` (NO sobrescribas el original):

```bash
# pasa game.asm por v32opt con las optimizaciones de -O1:
$ v32opt game.asm -o gameOpt.asm -O1
```

NOTA: el archivo de entrada es el único argumento que no es una opción, y
puede aparecer antes, después o entre las opciones (`v32opt -O1 -o
gameOpt.asm game.asm` funciona igual, en todas las plataformas). Usa `-o`
para dar nombre a la salida; sin ella, `game.asm` se escribe en
`gameOpt.asm`. Un segundo nombre de archivo es un error, en lugar de
ignorarse en silencio. Si la carpeta de la salida (`-o`, `--dot`) no
existe, se crea, así que `-o obj/gameOpt.asm` funciona en un árbol recién
clonado.

También puedes ejecutar `v32opt` con el argumento `-v`, y te dará un
informe general de las acciones de optimización que ha podido realizar:

```bash
# pasa game.asm por v32opt con las optimizaciones de -O1, mostrando estadísticas:
$ v32opt game.asm -o gameOpt.asm -O1 -v
```

Ahora deberías tener `gameOpt.asm` (o como hayas decidido llamarlo). Esta
es la forma "optimizada" de `game.asm`, resultado del trabajo de `v32opt`
sobre él.

Compara los tamaños de los archivos: el ahorro de espacio es una ganancia
de optimización habitual con relativamente poco esfuerzo (en la mayoría
de los casos, el archivo de ensamblador optimizado debería ser algo más
pequeño).

### continuar con el ensamblado

Llegado este punto, puedes continuar con el proceso de construcción de tu
CART de Vircon32, pasando el código de ensamblador optimizado (en
`gameOpt.asm`) por el ensamblador de Vircon32 para obtener el archivo
objeto resultante (`game.vbin` o `gameOpt.vbin`):

```bash
# ensambla gameOpt.asm
$ assemble -o gameOpt.vbin gameOpt.asm
```

Si todo va bien, el archivo de ensamblador optimizado debería ensamblarse
igual de bien que el `game.asm` original (se supone que sin problemas).

### generar los recursos del CART

Genera las texturas y los sonidos que vaya a incluir tu CART y crea tu
archivo de definición del CART `game.xml` (ten en cuenta que `v32lua`
genera automáticamente un archivo XML por defecto):

```bash
$ png2vircon -o background.vtex background.png
$ png2vircon -o sprites.vtex sprites.png
...
```

TEN EN CUENTA que tu archivo XML probablemente espera que el `.vbin` se
llame como el archivo de ensamblador original (`game.asm` -> `game.vbin`),
así que, o bien renombras el archivo `gameOpt.vbin`, o bien editas
`game.xml` para que use `gameOpt.vbin`. O, si te interesa comparar
rendimientos, haz una copia del XML, llámala `gameOpt.xml` y edítala para
que funcione con tu archivo optimizado. Así podrás construir ambos (sin
optimizar y optimizado) y comparar los resultados.

### empaquetar el CART

Por último, una vez que tengas todas las piezas en su sitio (el archivo
`.vbin`, los archivos `.vtex`/`.vsnd` que haya y el archivo `.xml`), puedes
construir el CART:

```bash
# construye el CART
$ packrom game.xml
```

En este punto, si no ha habido errores, deberías tener un `game.v32` que
puedes jugar en el emulador de Vircon32.

---

## Lenguajes de Origen: C, C++, Lua y Ensamblador

`v32opt` solo ve ensamblador, pero importa cómo se produjo ese
ensamblador. Las pasadas reconocen las formas de código y las
convenciones de etiquetas que generan los compiladores (etiquetas de
función `__function_<nombre>:`, sus etiquetas internas `..._return:`, el
marco estándar `PUSH BP` / `MOV BP, SP`, las directivas `pointer` para
direcciones de funciones, las cabeceras de bucle `..._start:`), y el modo
`-L` indica a las pasadas que siguen valores cómo interpretar los
inmediatos.

| Origen | Cadena de herramientas | Modo `-L` | Notas |
| --- | --- | --- | --- |
| C | `compile` (DevTools de Vircon32) | `c` (por defecto) | El objetivo principal; todas las pasadas están diseñadas en torno a esta salida. |
| C++ | `v32c++` → C → `compile` | `c` (por defecto) | El ensamblador *es* salida del compilador de C, así que todo lo dicho para C se aplica sin cambios (las vtables se convierten en tablas `pointer`, que DCE ya sigue). |
| Lua | `v32lua` | `lua` | Permite a las pasadas reconocer los valores NaN-boxed de v32lua (véase abajo). Procesar la salida de v32lua en modo C puede plegar, reenviar o eliminar por CSE la aritmética de empaquetado/desempaquetado (boxing/unboxing). |
| Ensamblador escrito a mano | — | `c` (por defecto) | Funciona, con las salvedades indicadas abajo. |
| CART desensamblado | `unpackrom` + `disassemble` | `c` | Solo es seguro sin ninguna pasada que cambie el tamaño -- véase abajo. |

### Modo Lua (`-L lua`)

`-L lua` (forma larga `--langmode lua`; el nombre del modo no distingue
mayúsculas de minúsculas) hace que las pasadas que siguen valores tengan
en cuenta el sistema de tipos empaquetados (boxed) de `v32lua`: las
construcciones de etiquetado/desetiquetado `BOXED_*` (OR/AND/IADD con un
inmediato empaquetado) nunca se pliegan, reenvían ni eliminan por CSE
como aritmética ordinaria; las etiquetas de NaN-boxing (`BOXED_*`,
`NAN_VALUE`, cualquier valor con el patrón de bits de NaN) nunca se
resuelven a través de `%define`; y la pasada de álgebra elimina la mitad
"¿es Nil?", demostrablemente muerta, de la prueba fija de veracidad del
compilador tras un productor de booleanos empaquetados. `-L c` (el valor
por defecto) mantiene el comportamiento simple del modo C. Las etiquetas
auxiliares internas `__global_*` de v32lua dentro del inicializador del
ámbito global se entienden en cualquiera de los dos modos. El modo también deja
que el análisis de vida de registros confíe en la convención del compilador: una
función alcanzada solo mediante `__builtin_exec` mantiene vivos en su `RET` solo
los registros de la ABI, lo que deja registros libres a las pasadas de promoción.
Con `-O2` y superior hay dos pasadas propias del modo: `lua-loop-var` (abajo) y la
extensión de `promote-loops` a través de llamadas (`-fno-promote-loops-calls`); `-O3`
añade `lua-loop-version` (abajo). El
efecto medido está en [doc/lua-loops.md](doc/lua-loops.md).

### Pistas del compilador (comentarios `;@`)

Un compilador puede decirle a `v32opt` lo que sabe en líneas de comentario `;@` (se
ensamblan como comentarios, así que nada más las nota): la convención de llamada
(`abi=caller-save` para v32cc, que ahorra a las pasadas de promoción un par
`PUSH`/`POP` por registro), qué palabras del marco tienen su dirección tomada
(`escapes=`, para que un solo `&x` ya no mantenga en memoria todas las variables
locales de la función), `noinline` y los accesos `volatile` (`;@v`, que nunca se
fusionan, reenvían ni eliminan). También puede transmitir lo que el programador pidió
en el código fuente: funciones `inline` / `always_inline` / `hot` / `cold` (el límite
de tamaño de la expansión en línea, y si los bucles de una función pueden crecer) y,
por bucle, `#pragma unroll N` / `nounroll` / hot / cold (`;@loop`). Un archivo sin
pistas se optimiza exactamente igual que antes. Un `;@v` sobre una instrucción que no
accede a memoria es una pista mal colocada: se informa una vez, al leer el archivo, y
no cambia nada más.
El formato y sus reglas están en [doc/hints.md](doc/hints.md).
Los marcadores de línea de código fuente (`;@src`, `-g`, `--strip-src`, `--check-src`) y los registros de variables (`;@var`, `;@scope`, `;@home`, `--check-vars`) se describen en [doc/srcmarks.md](doc/srcmarks.md); la eliminación de comprobaciones de tipo de `-L lua` (`-fpeephole-lua-checks`) usa las pistas `;@loop kind=for`, `;@cold` y `clobbers=`.

### Ensamblador escrito a mano

Usa el modo C por defecto. Conviene saber:

* **Las pasadas a nivel de función se guían por los nombres del
  compilador.** DCE, la inserción en línea, la eliminación del puntero de
  marco y las pasadas promote-* solo tratan como función una etiqueta de
  la forma `__function_<nombre>:`. El código bajo otras etiquetas nunca se
  considera para eliminarlo ni insertarlo en línea -- es seguro, pero esas
  pasadas tendrán poco que hacer a menos que sigas la misma convención.

* **Todo lo que solo se alcanza mediante una dirección calculada es
  invisible.** Una rutina `__function_` cuya dirección solo se forma
  aritméticamente, o a la que se salta mediante `JMP R0`/`CALL R0` sin
  ninguna referencia `pointer`/de operando a su nombre, puede ser
  eliminada por DCE; el código tras un `JMP` incondicional al que solo se
  entra mediante un salto calculado (sin etiqueta) lo elimina
  `peephole-jumps`. Hacer referencia a la etiqueta por su nombre en
  cualquier lugar (`MOV R0, __function_cb`, una directiva `pointer`) la
  mantiene viva.

* **Las etiquetas que terminan en `_start`** las toma como cabeceras de
  bucle la pasada `promote-loops`. La seguridad del bucle se juzga sobre
  toda la `__function_` en la que está (el código anterior a la primera de
  esas etiquetas cuenta como una sola función): un solo `MOV R1, BP` o
  `LEA R1, [BP-N]` en ella mantiene en memoria todos los bucles de esa
  función.

* Las directivas del ensamblador (`%define`, `%include`, directivas de
  datos, ...) nunca las borra ninguna pasada, y los valores enteros de
  `%define` se ven a través del símbolo salvo que se indique
  `-fno-resolve-defines`.

* **Las llamadas a macros son código desconocido.** `v32opt` no expande
  macros ni lee los archivos `%include`, así que no puede ver qué hace una
  línea como `SYS3 SYS_NUMBER, 20, 0, R1`. Todas las pasadas la tratan como
  una llamada a código que no ven: puede leer y escribir cualquier registro
  y la memoria, y nunca se modifica. El cuerpo de un bloque `%rep` es igual,
  y una `%macro` definida en el archivo se deja tal como está escrita. `-v`
  cuenta las llamadas a macros. Para que las pasadas vean su interior,
  expande antes el archivo (`v32as -E -P --keep-locals`), como hacen los
  scripts de construcción generados. (Antes de `20261218-dev` una llamada a
  macro se tomaba por una línea de datos, y `-O2` podía borrar la carga que
  preparaba su argumento.)

### CARTs desensamblados

La herramienta `disassemble` de Vircon32 da nombre a los destinos de
saltos y llamadas (`_label1`, `_label2`, ...), pero toda referencia a
*datos* en la ROM del programa -- literales de cadena, tablas, valores
iniciales -- sigue siendo una dirección fija (`MOV R0, 0x2000002C`).
`v32opt` no reubica esas direcciones, así que **cualquier optimización que
cambie el tamaño del código desplaza los datos a los que apuntan** y el
CART reconstruido lee la memoria equivocada. (Eliminar un único
prólogo/epílogo de marco de 4 palabras basta para romper todas las
cadenas del programa.) Trata la optimización de código desensamblado como
un experimento: compara con cuidado el CART original y el optimizado, y
espera que solo sobrevivan los programas sin referencias a datos
residentes en la ROM. Como las funciones desensambladas se llaman
`_labelN` y no `__function_<nombre>`, DCE y la inserción en línea también
tienen poco que hacer ahí.

---

## Uso y Niveles de Optimización

```bash
v32opt <entrada.asm> [-o salida.asm] [opciones]
```

| Opción | Descripción | Pasadas Incluidas |
| --- | --- | --- |
| `-O0` | **Sin Optimización** | Desactiva todas las pasadas de optimización (por defecto). |
| `-O1` | **Mirilla Local** | Activa las 17 optimizaciones locales (14 de mirilla sobre ventana, más la **escritura muerta de registro**, la **limpieza de copias** y el **valor absoluto**); `-L lua` añade `peephole-lua-checks`, 18 en total (con la salida de v32lua 20261120-dev o posterior elimina también la prueba muerta de memoria agotada tras `CALL __malloc` / `__malloc_owned`). |
| `-O2` | **Análisis Global** | Activa todas las pasadas de `-O1` + **CSE**, **Eliminación de Código Muerto (DCE)**, **Plegado Global de Constantes**, **Eliminación del Puntero de Marco** y **Promoción de Memoria a Registros** (`promote-regs`, `promote-leaf`, `promote-loops`) y, con `-L lua`, **Lecturas de la Variable de Bucle** (`lua-loop-var`). |
| `-O3` | **Agresivo** | Activa todas las pasadas de `-O2` + **Inserción de Funciones en Línea** + **Inversión de Bucles** + **Desenrollado de Bucles** (completo y parcial) + **Plegado del Índice** + **Reducción de Fuerza de Punteros** (`loop-strength`) + **Extracción de Código Invariante** (`loop-hoist`) + **Cargas Repetidas de Inmediatos** (`peephole-repeat-imm`) y, con `-L lua`, **Copias de Bucles sobre Tablas Globales** (`lua-loop-version`). |
| `-Os` | **Ahorro de Espacio** | `-O3` sin las pasadas de bucle (que duplican código o gastan un registro), sin `lua-loop-version` (que copia bucles) y sin `peephole-repeat-imm` (que solo limpia tras ellas); marcador de posición para un nivel dedicado al tamaño. |
| `-o <archivo>` | **Archivo de Salida** | Dónde escribir el ensamblador optimizado (por defecto: `<entrada>Opt.asm`). |
| `-v`, `--verbose` | **Modo Detallado** | Muestra estadísticas detalladas de las pasadas y el número de optimizaciones de cada iteración. |
| `-t` | **Modo de Pruebas** | Imprime un resumen `pasada:recuento` legible por máquina (más una línea `total:N`). |
| `-d` | **Marcado de Depuración** | Marca cada optimización en la propia salida con comentarios `; [DEBUG <pasada>] ...`. |
| `-L <c\|lua>`, `--langmode` | **Modo de Lenguaje** | `lua` activa el reconocimiento de tipos NaN-boxed para la salida de `v32lua`; `c` (por defecto) para C, C++ y ensamblador (véase [Lenguajes de Origen](#lenguajes-de-origen-c-c-lua-y-ensamblador)). |
| `--abi <auto\|stock\|caller-save>` | **Convención de Llamada** | `stock` (callee-save, el compilador estándar: lo que significa `auto` salvo que la entrada diga otra cosa) o `caller-save` (v32cc, v32lua): las pasadas de promoción no añaden entonces ningún `PUSH`/`POP`. `auto` lee la cabecera `;@hints` de la entrada (véase [Pistas del compilador](doc/hints.md), en inglés). |
| `--dot <archivo>` | **Exportar el CFG** | Exporta el Grafo de Flujo de Control a un archivo `.dot` de Graphviz para visualizarlo. |
| `--trigger-max=<N>` | **Límite de Bisección** | Presupuesto global del total de transformaciones aplicadas (véase abajo). |
| `--profile <archivo>` | **Bucles Guiados por Perfil** | Un perfil por líneas hecho con `scripts/v32prof.py`: los bucles calientes se desenrollan más, los fríos no se tocan (véase [Pasadas de bucles guiadas por perfil](#pasadas-de-bucles-guiadas-por-perfil---profile)). |
| `-f<ajuste>=N` | **Límites de los Bucles** | Los límites de tamaño de las pasadas de bucles (véase [Ajuste de las pasadas de bucles](#ajuste-de-las-pasadas-de-bucles)). |
| `-V`, `--version` / `-h`, `--help` | **Información** | Imprime la versión, o un resumen de uso, y termina. |

`v32opt` no muestra nada si todo va bien, salvo que se indique `-v` o
`-t`, y termina con código de salida `1` (y un mensaje en stderr) ante una
opción incorrecta, una entrada que falta o no se puede leer, o una salida
que no se puede escribir. (Las líneas de entrada pueden tener
cualquier longitud.)

### Filosofía de los niveles de optimización y consideraciones de depuración

En `v32opt`, los niveles de optimización se distinguen no solo por cuánto
reducen el binario, sino por su complejidad de cálculo, su impacto
estructural y su facilidad de depuración:

* **`-O1` (Mirillas Locales):** Opera sobre pequeñas ventanas deslizantes
de instrucciones (algunas pasadas miran más adelante, con un límite de
distancia de búsqueda). Son pasadas sin estado y de tiempo lineal que
limpian artefactos evidentes del compilador sin impacto estructural en el
programa ni efecto en la facilidad de depuración — el nivel de menor
riesgo. Dicho esto, "menor riesgo" no significa "sin riesgo" (véase
`ISSUES` para las limitaciones conocidas que quedan), así que sigue
mereciendo la pena probar jugando la versión optimizada frente a la
original.

* **`-O2` (Análisis Global y Limpieza Estructural):** Introduce Grafos de
Flujo de Control (CFG), seguimiento del flujo de datos en todo el programa
y modificaciones del marco de pila. Estas pasadas analizan bloques y
funciones completos para eliminar código inalcanzable, plegar constantes a
través de saltos, suprimir sobrecarga redundante y mantener las variables
locales de pila en registros (las pasadas `promote-*` necesitan conocer la
función entera -- qué direcciones del marco escapan, qué registros están
demostrablemente libres --, por eso están aquí y no entre las pasadas de
mirilla).

* **`-O3` (Transformaciones Agresivas):** Realiza modificaciones profundas
que cambian tamaño del binario por velocidad de ejecución: la inserción de
funciones en línea, que borra por completo los límites entre funciones, y las
pasadas de bucles (inversión, desenrollado completo y parcial, plegado del
índice, reducción de fuerza de punteros), que copian código o gastan un registro. Sus límites se pueden ajustar por programa y guiar
con un perfil medido (véase [USAGE.md](USAGE.md)).

#### Por qué la Eliminación del Puntero de Marco está en `-O2`

Desde un punto de vista puramente de diseño de compiladores, la
Eliminación del Puntero de Marco (`omit_frame_pointers`) parece una
optimización de `-O1` de manual: solo requiere un recorrido lineal rápido,
*siempre* reduce el número de instrucciones y el tamaño del binario, y
ofrece mejoras inmediatas de velocidad en las funciones hoja.

Sin embargo, la subimos deliberadamente a `-O2`. Los prólogos de función
estándar (`PUSH BP` seguido de `MOV BP, SP`) crean una lista enlazada
estable de marcos de pila en memoria. Cuando se eliminan los punteros de
marco, los emuladores y depuradores ya no pueden recorrer hacia atrás
desde `BP` para generar trazas limpias de la pila de llamadas durante los
fallos en tiempo de ejecución. Al situar `omit_frame_pointers` en `-O2`,
`-O1` sigue siendo un nivel de alto rendimiento y, a la vez, 100% "seguro
para depurar".

### Control individual de las optimizaciones

Puedes activar o desactivar pasadas concretas con `-f<nombre>` y
`-fno-<nombre>`:

```bash
# Ejemplo: ejecutar O2 pero desactivar las cadenas de saltos y la promoción de registros en bucles
$ v32opt game.asm -O2 -fno-peephole-jmp-chain -fno-promote-loops
```

---

## Fase 1: Optimizaciones Locales de Mirilla (`-O1`)

La fase 1 opera sobre una ventana deslizante de instrucciones, limpiando
la salida redundante del compilador y simplificando secuencias locales de
instrucciones. Las optimizaciones de esta categoría se consideran las que
menos probabilidades tienen de romper gravemente el código resultante, y
aun así ofrecen cierta mejora de espacio o de rendimiento.

Si estás empezando con la optimización, prueba `-O1` y continúa con tu
construcción, comparando tanto el tamaño del archivo ASM resultante como
el comportamiento en ejecución. Si deseas más optimización (lo que puede
conllevar el riesgo de un ensamblador roto o un comportamiento erróneo en
ejecución), puedes avanzar a los niveles de optimización superiores.

### Eliminación de Pares de Instrucciones Adyacentes (`peephole-pairs`)

Examina pares consecutivos para eliminar operaciones redundantes, como
las instrucciones de Conversión de Entero a Booleano (`CIB`)
inmediatamente después de una comparación destructiva (`IEQ`/`INE`, que
ya dejan un `0` o `1` limpio en el registro de destino), las dobles
negaciones a nivel de bits (`BNOT`) y las operaciones de pila de efecto
neto nulo (`PUSH`/`POP`).

```vircon32
; ANTES                  ; DESPUÉS
IEQ R1, R2               IEQ R1, R2
CIB R1                   ; (CIB eliminado: IEQ ya produce 0 o 1)

BNOT R3
BNOT R3                  ; (La doble negación se anula)

PUSH R4
POP R4                   ; (Par PUSH/POP eliminado)
```

Quienes entiendan ensamblador verán que, en general, son secuencias
inútiles que consumen ciclos de CPU sin aportar nada a tu juego.
Eliminarlas significa menos ciclos consumidos por fotograma (y eso
*podría* mejorar el rendimiento).

### Simplificación Algebraica (`peephole-algebra`)

Elimina los movimientos de un registro a sí mismo (`MOV r, r`) y la
aritmética identidad (`IADD`/`ISUB` con `0`). También convierte las
multiplicaciones por 2 en sumas consigo mismo (`IADD r, r`) por claridad
idiomática. `FSUB r, 0.0` también desaparece: `x - 0.0` es `x` para todo
flotante, `-0.0` incluido. `FADD r, 0.0` y `FSUB r, -0.0` se conservan,
porque ambas convierten `-0.0` en `+0.0`.

```vircon32
; ANTES                              ; DESPUÉS
MOV R1, R1                           ; (Movimiento a sí mismo eliminado)

IADD R2, 0                           ; (Suma identidad eliminada)

IMUL R3, 2                           IADD R3, R3

FSUB R4, 0.0                         ; (x - 0.0 eliminada)
```

Al igual que con la eliminación de pares, busca operaciones matemáticas
evidentes que no producen ningún cambio. Pueden quitarse con seguridad,
lo que reduce los ciclos por fotograma.

### Reenvío de Almacenamiento a Carga (`peephole-forwarding`)

Cuando un valor se almacena desde un registro en memoria y se vuelve a
cargar inmediatamente desde esa misma dirección de memoria en otro
registro, la lectura de memoria se sustituye por un movimiento directo de
registro a registro.

```vircon32
; ANTES                              ; DESPUÉS
MOV [R1+4], R2                       MOV [R1+4], R2
MOV R3, [R1+4]                       MOV R3, R2
```

Aunque esto quizá no aporte una mejora de rendimiento notable, debería
ahorrarte 1 palabra de espacio, ya que el `MOV` resultante entre dos
registros solo necesita 1 palabra para almacenar la instrucción, mientras
que cualquier referencia indirecta requiere una segunda palabra adicional
para el valor inmediato o la dirección.

Un almacenamiento a través de otro registro base puede tocar la misma
palabra, así que la búsqueda se detiene ahí. Uno en otra dirección constante
(un número o un `%define` numérico, en ambos lados) no puede, y la búsqueda
sigue.

### Eliminación de Recargas Redundantes (`peephole-compiler-myopia`)

Elimina la recarga de un valor que se acaba de almacenar desde el mismo
registro en la misma posición de memoria, cuando nada entre medias ha
cambiado la memoria ni los registros implicados.

```vircon32
; ANTES                              ; DESPUÉS
MOV [R1+4], R2                       MOV [R1+4], R2
MOV R2, [R1+4]                       ; (Recarga eliminada: R2 aún lo contiene)
```

Un artefacto habitual del compilador: el generador de código escribe un
temporal de vuelta en su posición de pila y lo vuelve a leer de inmediato,
antes de que nada haya podido cambiarlo.

### Valor Absoluto (`peephole-abs`)

Un valor absoluto entero escrito como comparación, salto y negación se
convierte en `IABS`:

```vircon32
; ANTES                              ; DESPUÉS
MOV R0, R4                           MOV R0, R4
ILT R0, 0                            IABS R4
JF  R0, done
ISGN R4
done:
```

La comparación puede ser `ILT`/`ILE` con `JF` o `IGE`/`IGT` con `JT`, contra 0,
y la negación `ISGN` o `IMUL r, -1`. La misma forma sobre una palabra del marco
(carga, comparación, salto, carga, negación, almacenamiento, como la deja el
código compilado sin promover) pasa a ser carga, `IABS`, almacenamiento. El resultado de la comparación no debe leerse después. La forma
en coma flotante no se toca: difiere de `FABS` con `-0.0` y con los NaN. Un
`if`/`else` que calcula los dos casos por separado no se reconoce.

### Eliminación de Saltos Redundantes (`peephole-jumps`)

Cuatro limpiezas locales del flujo de control: elimina los
`JMP`/`JT`/`JF` que apuntan directamente a la etiqueta que sigue
inmediatamente a la instrucción (un `JMP` también cuando entre él y su destino
solo hay otras etiquetas, comentarios y líneas en blanco, cualquier número de
etiquetas: el salto cae igualmente en la instrucción siguiente; una directiva
corta la serie, y `JT`/`JF` conservan la forma de una sola etiqueta); invierte los pares de rama sobre salto
(`JF R, L1; JMP L2; L1:` se convierte en `JT R, L2; L1:`); y elimina el
código que un `JMP` incondicional vuelve inalcanzable (hasta la siguiente
etiqueta, que se conserva).

```vircon32
; ANTES                              ; DESPUÉS
JMP loop_continue                    ; (Salto a la instrucción siguiente eliminado)
loop_continue:                       loop_continue:
```

### Eliminación de Movimientos Redundantes y Simétricos (`peephole-movs`)

Elimina los movimientos duplicados consecutivos (`MOV R1, X; MOV R1, X`)
y los movimientos "espejo", en los que dos registros intercambian valores
dos veces sin modificación (`MOV R1, R2; MOV R2, R1`).

```vircon32
; ANTES                              ; DESPUÉS
MOV R1, 100                          MOV R1, 100
MOV R1, 100                          ; (Movimiento duplicado eliminado)

MOV R2, R3                           MOV R2, R3
MOV R3, R2                           ; (Movimiento espejo eliminado)
```

### Combinación de Operaciones con Inmediatos (`peephole-immediates`)

Combina sumas o restas sucesivas sobre el mismo registro con operandos
inmediatos en una sola operación combinada. Si las operaciones se anulan
a cero, se eliminan ambas.

```vircon32
; ANTES                              ; DESPUÉS
IADD R1, 5                           IADD R1, 2
ISUB R1, 3
IADD R2, 10                          ; (Ambas eliminadas: +10 -10 = 0)
ISUB R2, 10
```

### Reducción de Fuerza (`peephole-reduce`)

Simplifica operaciones aritméticas con constantes especiales. Las
multiplicaciones por `0` se convierten en `MOV 0`, las multiplicaciones o
divisiones por `1` se eliminan, y las multiplicaciones por `2` se
convierten en sumas. En las formas de coma flotante solo se aplican las
identidades exactas (`FMUL r, 1.0`, `FDIV r, 1.0`) — `FMUL r, 0.0` se deja
deliberadamente como está, ya que `Inf/NaN * 0.0` es `NaN`, no `0.0`.

```vircon32
; ANTES                              ; DESPUÉS
IMUL R1, 0                           MOV R1, 0
IMUL R2, 1                           ; (Multiplicación identidad eliminada)
IDIV R3, 1                           ; (División identidad eliminada)
IMUL R4, 2                           IADD R4, R4
```

En muchas otras CPU, las instrucciones de multiplicación y división
pueden ser más "costosas" en ciclos. En Vircon32 eso no es un problema.
Aun así, simplificar las operaciones puede ayudar a la legibilidad
general.

### Optimizaciones de Desplazamiento (`peephole-shifts`)

Elimina los desplazamientos nulos por `0` y convierte los desplazamientos
a la izquierda de `1` (`SHL r, 1`) en sumas consigo mismo (`IADD r, r`).

```vircon32
; ANTES                              ; DESPUÉS
SHL R1, 0                            ; (Desplazamiento por 0 eliminado)

SHL R2, 1                            IADD R2, R2
```

### Plegado de Comparaciones con Cero (`peephole-zero-test`)

Los saltos condicionales de Vircon32 ya comparan un registro con cero
(`JT` salta cuando no es cero, `JF` cuando es cero), así que calcular
antes la comparación es redundante. Esta pasada integra la comparación en
el salto, tanto cuando se comprueba una copia como cuando el valor se
comprueba en su sitio.

```vircon32
; ANTES                              ; DESPUÉS
MOV R0, R4
IEQ R0, 0
JT  R0, __slow_path                  JF  R4, __slow_path

INE R5, 0
JF  R5, __is_zero                    JF  R5, __is_zero
```

El código original deja el resultado de la comparación (0 o 1) en el
registro auxiliar, así que la reescritura solo se aplica cuando está
demostrado que ese registro no se vuelve a leer en **ninguno** de los dos
lados de la rama. La demostración sigue los saltos y examina las
funciones llamadas; todo lo que no puede seguir (un salto o llamada
calculados, los registros `R11`-`R15`, una función llamada que pueda leer
el registro) deja el código intacto. Solo comparaciones de enteros: `FEQ`
trata `-0.0` como cero, mientras que `JF` comprueba los bits en bruto.

v32lua genera esta forma en cada búsqueda en tabla en línea, así que en
los programas en modo Lua elimina aproximadamente el 3% de todas las
instrucciones.

### Escrituras Muertas de Registro (`peephole-dead-regs`)

La salida del compilador (y la de las pasadas de promoción) está llena de
instrucciones que solo escriben un registro que nadie vuelve a leer: un
temporal copiado a su sitio y nunca usado, un valor sobrescrito por la
instrucción siguiente, el resultado de una comparación que se descarta. Esta
pasada las elimina.

```vircon32
; ANTES                              ; DESPUÉS
MOV  R1, R6                          ; (R1 no se lee más)
ILT  R0, R6                          ILT  R0, R6
MOV  R0, R4                          ; (R0 se reescribe al inicio del bucle)
JMP  __loop                          JMP  __loop
```

Solo son candidatas las instrucciones cuyo único efecto es la escritura del
registro (`MOV`, `LEA`, la aritmética entera y de coma flotante, los
desplazamientos, la lógica, las comparaciones y las conversiones): nunca
`IN`/`POP`, las divisiones y los `MOD` ni las funciones trascendentes (pueden
provocar errores), `MOVS`/`SETS`/`CMPS` ni `CALL`. Una escritura se elimina
solo cuando `liveness.c` -- la consulta que tiene en cuenta el flujo de control
y que usa `peephole-zero-test` -- demuestra que el registro no se lee en ningún
camino (sigue los saltos y mira dentro de las funciones llamadas; todo lo que no
puede seguir cuenta como "leído"). `R0` está vivo en cada `RET` (el valor de
retorno), y también cualquier registro que un llamador directo lea tras la
llamada: el auxiliar de división sin signo de v32cc devuelve el resto en `R1`, y
una escritura en él no está muerta.

### Limpieza de Copias (`peephole-copies`)

Cancela las copias de registro que quedan tras mover un valor a un
registro para operar. Dos reescrituras sobre código lineal (sin etiqueta,
salto ni llamada):

```vircon32
; ANTES                              ; DESPUÉS
MOV  R1, R4                          IADD R4, 1
IADD R1, 1
MOV  R4, R1                          ; (copia de entrada, operación, copia de salida: R1 muerto)

MOV  R1, R6                          ; (R1 ya muerto: eliminado)
ILT  R0, R1                          ILT  R0, R6
```

*Coalescencia:* `MOV Rt, Rs / ... / MOV Rs, Rt` alrededor de una ventana
que no menciona `Rs`, con `Rt` muerto después, equivale a la ventana renombrada
a `Rs` sin ninguna de las dos copias. *Propagación:* tras `MOV Rt, Rs`, las
lecturas de `Rt` hasta la siguiente escritura de cualquiera de los dos leen `Rs`;
la copia se va entonces si `Rt` queda muerto. Junto con `peephole-dead-regs` esto
es lo que hace rentable la promoción a registros: la promoción convierte `[BP-2]`
en `R4` pero deja una copia por cada uso, y estas dos pasadas las cancelan.

*Propagación de inmediatos:* tras `MOV Rt, imm`, las lecturas de `Rt` pasan a
ser el inmediato, cuando son como máximo dos, cada una tiene una forma que lo
admite y `Rt` queda muerto tras la última (así el `MOV` se va):

```vircon32
; ANTES                              ; DESPUÉS
MOV  R1, 5                           IADD R0, 5
IADD R0, R1

MOV  R1, global_arr                  MOV  R0, [global_arr]
MOV  R0, [R1]

MOV  R1, 19                          MOV  [19], R0
MOV  [R1], R0
```

Las formas son `OP Rd, Rt` (las operaciones enteras de la ALU y las
comparaciones), `MOV Rd, [Rt]` y `MOV [Rt], Rs` sin desplazamiento. Solo
literales enteros y símbolos simples, nada volátil, y ninguna
etiqueta, salto ni `CALL` entre el `MOV` y los usos. El desenrollado completo
deja `MOV R1, 19 / MOV [R1], R0` en cada copia del cuerpo; esto lo deja en una
instrucción.

*Inmediatos de coma flotante:* las operaciones de coma flotante (`FADD FSUB FMUL
FDIV FMIN FMAX FEQ FNE FGT FGE FLT FLE`) también aceptan el inmediato, y la regla
va por la palabra que contenía el registro, no por su grafía, porque v32as lee un
literal entero en una operación de coma flotante como un número que hay que convertir
(`FADD R0, 0x40200000` suma 1075838976.0, mientras que `MOV R1, 0x40200000` pone la
palabra 0x40200000 en `R1`):

```vircon32
; ANTES                              ; DESPUÉS
MOV  R1, 1.5                         FADD R0, 1.5
FADD R0, R1

MOV  R1, 0x40200000                  FMUL R0, 2.5       ; (la palabra hexadecimal reescrita como
FMUL R0, R1                                             ;  el flotante decimal con los mismos bits)
```

Un literal decimal de coma flotante se copia tal cual (a una operación de coma
flotante o a un `MOV` de registro, nunca a una operación entera ni a una
dirección); un literal entero hexadecimal o decimal va a una operación de coma
flotante solo reescrito como un flotante decimal que se lee exactamente como esa
palabra. Se rechazan, y quedan
como están: un literal entero sin esa grafía (`MOV R1, 5 / FADD R0, R1`: la palabra
5 es un desnormal), un NaN, un infinito, un desnormal y un símbolo.

### Eliminación de Almacenamientos Muertos (`peephole-dead-stores`)

Elimina los almacenamientos en memoria que se sobrescriben inmediatamente
con un almacenamiento posterior en la misma dirección de memoria
indirecta, sin una lectura intermedia.

```vircon32
; ANTES                              ; DESPUÉS
MOV [R1+0], R2                       ; (Almacenamiento sobrescrito eliminado)
MOV [R1+0], R3                       MOV [R1+0], R3
```

### Eliminación de Cargas Redundantes (`peephole-loads`)

Cuando dos registros cargan sucesivamente desde la misma dirección de
memoria indirecta, la segunda carga se sustituye por un movimiento
directo desde el registro de destino de la primera.

```vircon32
; ANTES                              ; DESPUÉS
MOV R1, [R2+8]                       MOV R1, [R2+8]
MOV R3, [R2+8]                       MOV R3, R1
```

De nuevo, el `MOV R3, R1` acabará ahorrando una palabra, ya que no
necesita hacer referencia a ningún dato inmediato.

### Plegado de Inmediatos (`peephole-immediate-prop`)

A pesar de su nombre, esta pasada pliega constantes *dentro* de un
registro, en lugar de propagarlas a otras instrucciones. Hace tres cosas
con inmediatos enteros sobre un registro de destino:

* elimina la aritmética identidad (`IADD`/`ISUB` por `0`, `IMUL`/`IDIV`
  por `1`);

* pliega un `MOV` de constante en un `IADD`/`ISUB`/`IMUL` posterior del
  mismo registro (nunca a través de una lectura o escritura de ese
  registro, de una rama condicional ni de un límite de
  etiqueta/salto/llamada);

* fusiona inmediatos `IADD`/`ISUB` adyacentes sobre el mismo registro,
  eliminando el par por completo cuando se anulan.

```vircon32
; ANTES                              ; DESPUÉS
MOV R1, 10                           MOV R1, 15
IADD R1, 5                           ; (Plegado en el MOV)

IADD R2, 5                           IADD R2, 2
ISUB R2, 3                           ; (Fusionado)
```

Un plegado cuyo resultado no cabría en un literal de 32 bits (la
aritmética se desbordó) se deja como está. `MOV R1, 42` / `IADD R2, R1`
*no* se reescribe como `IADD R2, 42` -- eso costaría una palabra en lugar
de ahorrarla.

### Eliminación de Cadenas de Saltos (`peephole-jmp-chain`)

Acorta la indirección de saltos. Todo `JMP`, `JT` o `JF` -- esté donde
esté en el programa -- cuya etiqueta de destino lleve directamente a otro
`JMP <etiqueta>` incondicional se redirige al final de la cadena, tenga
los saltos que tenga. Una vez redirigido el último usuario de la etiqueta
de un salto intermedio, ese salto intermedio se elimina.

```vircon32
; ANTES                              ; DESPUÉS
JT  R0, label_step1                  JT  R0, label_final
...                                  ...
JMP label_step1                      JMP label_final
...                                  ...
label_step1:                         label_step1:
JMP label_step2                      ; (Salto intermedio eliminado)
label_step2:                         label_step2:
JMP label_final                      ; (Salto intermedio eliminado)
```

"Lleva directamente a" admite otras etiquetas, comentarios y líneas en
blanco entre la etiqueta y su `JMP`; cualquier directiva termina la
búsqueda. Una cadena que vuelve sobre sí misma (`L: JMP L`) se deja como
está, y una que termina en un salto calculado (`JMP R0`) solo se sigue
hasta su última etiqueta.

NOTA: un salto intermedio solo se elimina cuando nada más puede
alcanzarlo: ninguna etiqueta situada justo encima se referencia en ningún
lugar del programa (como destino de salto o llamada, mediante
`MOV R0, etiqueta` que toma su dirección, mediante una directiva
`pointer`, ...), y ningún código puede caer en él (la instrucción anterior
debe ser a su vez una transferencia incondicional; un salto al principio
mismo del programa es el punto de entrada del arranque y siempre se
conserva). En caso contrario se conserva y sigue encaminando
correctamente a sus usuarios restantes.

---

## Fase 2: Flujo de Datos Global y Código Muerto (`-O2`)

La fase 2 construye un **Grafo de Flujo de Control (CFG)** sobre los
bloques básicos para realizar un análisis de flujo de datos en todo el
programa.

### Eliminación de Subexpresiones Comunes (CSE)

**Qué hace:** Detecta y elimina cálculos redundantes dentro de los
bloques básicos. Cuando se aplica la misma operación a los mismos
operandos de origen (tras inicializaciones `MOV` idénticas), la segunda
aparición se sustituye por un `MOV` desde el registro del primer
resultado. En Vircon32, donde todas las instrucciones tardan 1 ciclo,
esto **reduce el tamaño del código** al eliminar palabras duplicadas.

---

#### **Patrón**
```
MOV Rx, A    ; Calcula Rx = A
OP Rx, B     ; Calcula Rx = Rx OP B
...
MOV Ry, A    ; Reinicializa Ry = A (igual que Rx)
OP Ry, B     ; -- CSE sustituye esto por: MOV Ry, Rx
```

---

#### **Ejemplos**

| Antes | Después | Ahorro |
|--------|-------|---------|
| `MOV R1, R5`<br>`IADD R1, R2`<br>`MOV R3, R5`<br>`IADD R3, R2` | `MOV R1, R5`<br>`IADD R1, R2`<br>`MOV R3, R5`<br>`MOV R3, R1` | 0 palabras por sí solo (operación de 1 palabra → `MOV` de 1 palabra); véase abajo |
| `MOV R1, R5`<br>`IMUL R1, 42`<br>`MOV R3, R5`<br>`IMUL R3, 42` | `MOV R1, R5`<br>`IMUL R1, 42`<br>`MOV R3, R5`<br>`MOV R3, R1` | **1 palabra** (`IMUL` + inmediato = 2 palabras, `MOV` = 1) |
| `MOV R1, R5`<br>`FADD R1, R2`<br>`MOV R3, R5`<br>`FADD R3, R2` | `MOV R1, R5`<br>`FADD R1, R2`<br>`MOV R3, R5`<br>`MOV R3, R1` | 0 palabras por sí solo; véase abajo |

El `MOV R3, R5` de reinicialización queda muerto (se sobrescribe de
inmediato), y en `-O2` lo elimina `peephole-dead-stores` -- así que, en
una ejecución completa de `-O2`, cada fila anterior ahorra una palabra
más.

---

#### **Operaciones Soportadas**

Todas las operaciones aritméticas, lógicas y de coma flotante:

`IADD`, `ISUB`, `IMUL`, `IDIV`, `AND`, `OR`, `XOR`, `FADD`, `FSUB`,
`FMUL`, etc. Funciona con registros e inmediatos (incluidos los
negativos), y respeta:

- ✅ Los límites del flujo de control (`JMP`, `JT`, `JF`, `CALL`, `RET`, etiquetas)
- ✅ Las modificaciones de registros entre expresiones
- ✅ Las operaciones distintas (p. ej., `IADD` ≠ `ISUB`)

### Eliminación de Funciones Muertas (`dce`)

Realiza un análisis de alcanzabilidad a partir de las raíces conocidas
del programa -- el código anterior a la primera función (la ruta de
arranque), `__function_main` / `main` / `_start` / `start` / `__start`,
las rutinas de inicialización global (`__init_globals`,
`__function_init`, el inicializador del ámbito global de v32lua), las
etiquetas que contienen `ISR` o `interrupt`, las etiquetas de datos y toda
función nombrada en una directiva `pointer`. Cualquier función cuyo
nombre aparezca como operando de código alcanzable (un `CALL`, o un
`MOV R0, __function_cb` que toma su dirección) pasa a ser alcanzable a su
vez; las funciones (etiquetas de la forma `__function_<nombre>:`) que
nunca se alcanzan se eliminan.

```vircon32
; ANTES                              ; DESPUÉS
__function_main:                     __function_main:
    CALL __function_init                 CALL __function_init
    RET                                  RET

__function_unused:                   ; (Función inalcanzable eliminada)
    MOV R1, 0
    RET
```

Pensado sobre todo para el compilador de lua, ya que las versiones
recientes del compilador de C de Vircon32 ya realizan una forma de
eliminación de funciones muertas durante la compilación (C++ pasa por ese
mismo compilador de C).

### Propagación y Plegado Global de Constantes (`constant-folding`)

Usa un algoritmo de lista de trabajo basado en retículos sobre el CFG
para seguir las constantes conocidas de los registros a través de los
límites de los bloques. Pliega la aritmética constante y sustituye las
referencias a registros por valores inmediatos a través de saltos y
ramas, invalidando el estado de forma segura en las llamadas a funciones
(`CALL`) o en las escrituras indirectas.

```vircon32
; ANTES                              ; DESPUÉS
block_1:                             block_1:
    MOV R1, 10                           MOV R1, 10
    JMP block_2                          JMP block_2
block_2:                             block_2:
    MOV R2, R1                           MOV R2, 10
```

Ten en cuenta que esto cambia palabras por inmediatos (`MOV R2, 10` ocupa
dos palabras, mientras que `MOV R2, R1` ocupaba una), así que por sí solo
puede *aumentar* el binario ensamblado; su beneficio está en las
optimizaciones de mirilla basadas en inmediatos que habilita después.

El grafo solo tiene aristas de salto y de continuación, así que un bloque al
que el control llega también de otra forma empieza con **todos los registros
desconocidos**, digan lo que digan sus predecesores: un bloque cuya etiqueta es
destino de un `CALL` (entrada de función: con `f0: MOV R6, 5` / `f1: MOV R2, R6`
y un `CALL f1` en otro sitio, `R6` no vale 5 en `f1`), uno cuya etiqueta se
menciona de cualquier otra forma que como destino de `JMP`/`JT`/`JF`/`CALL`
(`MOV R0, f1`, `pointer f1`: se toma la dirección, así que un `JMP` o `CALL`
calculado puede llegar ahí), el primer bloque del programa y uno sin
predecesores.

### Eliminación del Puntero de Marco (`omit-frame-pointers`)

Examina cuerpos de función completos para comprobar si el registro
Puntero Base (`BP`) se referencia o desreferencia alguna vez en las
instrucciones de la función. En las funciones donde `BP` nunca se toca
(como pequeñas funciones matemáticas hoja, funciones de acceso o
funciones que solo usan los registros de propósito general `R0–R15`),
elimina por completo el prólogo estándar de la función (`PUSH BP`,
`MOV BP, SP`) y el epílogo (`MOV SP, BP`, `POP BP`). Cualquier referencia
relativa a BP cuenta como "tocar" BP — tanto las posiciones de parámetros
(`[BP+N]`) COMO las de variables locales (`[BP-N]`), ya que ambas acceden
a la memoria a través del puntero de marco.

Esto suprime 4 instrucciones redundantes de pila y memoria en cada
invocación, reduciendo notablemente la sobrecarga de ciclos y el tamaño
total del binario sin alterar la lógica de los registros.

```vircon32
; ANTES                  ; DESPUÉS
__function_add:          __function_add:
    PUSH BP                  ; (Preparación del marco en el prólogo eliminada)
    MOV BP, SP               ;
    IADD R1, R2              IADD R1, R2
    MOV R0, R1               MOV R0, R1
    MOV SP, BP               ; (Liberación del marco en el epílogo eliminada)
    POP BP                   ;
    RET                      RET
```

Una etiqueta que nada referencia (las etiquetas de las copias de un bucle
desenrollado) no cuenta como uso del marco; un cuerpo que salta fuera de la
función (al epílogo de otra) lo conserva, porque ese epílogo hace `POP BP`.

*Limpieza del marco.* Antes de mirar `BP`, la pasada reduce el marco de una
función cuyos locales han pasado a registros o han desaparecido con el
desenrollado completo. En una función con la forma `PUSH BP / MOV BP, SP /
[ISUB SP, N] / [PUSH Ra / PUSH Rb ...] / cuerpo / (en cada RET) [POP Rb / POP Ra]
/ MOV SP, BP / POP BP / RET`:

* Un **guardado de registro** que nada usa (`PUSH Rn` ... `POP Rn`,
  `R1`-`R10`) se va con todos sus `POP`, salvo que `Rn` aparezca en el cuerpo,
  la función tenga un `CALL` (el compilador estándar no es siempre callee-save:
  el guardado puede proteger al llamador de un llamado), o un operando `[SP+k]`
  o `[BP-k]` pueda alcanzar la palabra guardada.
* Un **`ISUB SP, N`** se va cuando no queda ningún `[BP-k]`, salvo que un
  `[SP+k]` llegue al espacio que reserva (argumentos de una llamada preparados
  con `MOV [SP+k], x`).
* Cuando ambos han desaparecido, una función hoja pequeña solo tiene
  `PUSH BP / MOV BP, SP ... MOV SP, BP / POP BP`, que la pasada anterior
  elimina: `clear16` (`for (i = 0; i < 16; i++) arr[i] = 0`) desenrollada
  queda en dieciséis almacenamientos y un `RET`.

La función debe tener exactamente esa forma, sin salto calculado, sin salto
hacia fuera, sin directivas, sin escape de `BP` ni `SP` (`MOV R1, SP`,
`LEA R1, [BP-2]`), sin otra escritura de `SP` que `PUSH`/`POP` e
`ISUB`/`IADD SP, <entero>`, y con las pilas equilibradas en cada etiqueta y
salto; si no, se deja como está. `--trigger-max` cuenta una posición por
guardado eliminado y una por `ISUB` eliminado.

---

## Fase 3: Inserción en Línea y Optimización de Bucles (`-O3`)

### Inserción de Funciones en Línea (`inline`)

Identifica funciones triviales (de ejecución corta y flujo de control
simple) y sustituye sus llamadas `CALL` directamente por el cuerpo de la
función. Esto elimina la sobrecarga de los saltos de llamada y retorno y
expone nuevas oportunidades de mirilla locales en el punto de llamada.

> **Opciones de diagnóstico:** Limita la inserción en línea con
> `-finline-max=N` o excluye funciones concretas con
> `-finline-exclude=<nombre>`.

```vircon32
; ANTES                              ; DESPUÉS
CALL __function_add_one              IADD R1, 1
...                                  ...
__function_add_one:                  __function_add_one:
    IADD R1, 1                           IADD R1, 1
    RET                                  RET
```

Esta optimización ha demostrado ser la de mayor impacto en cuanto a
mejoras apreciables (de rendimiento y de espacio, por cómo puede eliminar
un montón de instrucciones innecesarias relacionadas con la preparación y
la liberación de una función). Pero también se considera bastante
*agresiva* por el grado en que modifica tu código.


### Inversión de Bucles (`loop-invert`)

Ambos compiladores generan bucles con la prueba arriba, así que cada
iteración ejecuta dos saltos: el condicional de la prueba y el de retorno.
La inversión convierte el salto de retorno en una copia de la prueba más un
salto condicional directo al cuerpo, ahorrando un salto (un ciclo) por
iteración:

```vircon32
; ANTES                           ; DESPUÉS
__for_1_start:                    __for_1_start:
    MOV R0, R1                        MOV R0, R1
    ILT R0, R2                        ILT R0, R2
    JF  R0, __for_1_end               JF  R0, __for_1_end
    ...cuerpo...                  __v32opt_loop_1:
    JMP __for_1_start                 ...cuerpo...
__for_1_end:                          MOV R0, R1
                                      ILT R0, R2
                                      JT  R0, __v32opt_loop_1
                                  __for_1_end:
```

La copia superior de la prueba se conserva, así que la entrada al bucle y
cualquier otro salto al inicio (un `continue` en un `while`) siguen viendo
primero la prueba. Un bucle que se ejecuta cero o una vez no cuesta nada
extra; cada iteración adicional ahorra un ciclo, a cambio del tamaño de la
prueba una vez (como máximo 8 instrucciones).

Es simple duplicación de cola del código en el destino del salto, así que no
se lee ni escribe ningún registro que no se hiciera antes. Solo se reescribe
un salto de retorno si la prueba es código lineal (sin etiqueta, `CALL` ni
otro salto), el salto es hacia atrás, el código tras el salto empieza con la
etiqueta de salida de la prueba (así la continuación es la salida del bucle),
las etiquetas están definidas una sola vez
(las etiquetas `.local` por defecto de v32cc se repiten por función: usa
`--standard`) y el destino no es la entrada de una función. Se ejecuta una
vez, tras las pasadas promote (que reconocen un bucle por su salto de
retorno) y antes de la limpieza final. Forma parte de `-O3`, no de `-O2` ni
`-Os`, porque cambia tamaño de código por velocidad; `-floop-invert` la
activa por separado.


### Desenrollado Completo de Bucles (`loop-unroll`)

Un bucle contado cuyo número de iteraciones es una constante de compilación
se sustituye por esa cantidad de copias de su cuerpo, sin prueba ni salto de
retorno:

```vircon32
; ANTES                           ; DESPUÉS (4 iteraciones)
    MOV R4, 0
__for_1_start:                        ...cuerpo, R4 = 0...
    MOV R0, R4                        IADD R4, 1
    ILT R0, 4                         ...cuerpo, R4 = 1...
    JF  R0, __for_1_end               IADD R4, 1
    ...cuerpo...                      ...                (2 copias más)
    IADD R4, 1                    __for_1_end:
    JMP __for_1_start
__for_1_end:
```

Por iteración se eliminan la prueba (3 instrucciones) y el salto de retorno (1).
Cada copia conserva su `IADD Ri, paso`, así que el contador vale lo mismo que
antes en todas partes, y en cada copia las lecturas del contador donde se
acepta un inmediato se sustituyen por su valor (`global_arr + i` pasa a ser una
dirección que las pasadas de limpieza pueden plegar). La forma de bucle
reconocida es la que dejan los compiladores y `promote-*`: `MOV Ri, <imm>` como
última escritura de `Ri` antes de la etiqueta de inicio, una prueba
`MOV Rc, Ri / I<cmp> Rc, <imm> / JF Rc, end`, un cuerpo, `IADD/ISUB Ri, <imm>` y
`JMP start`.

Corrección: el número de iteraciones se calcula con el valor inicial y el paso
constantes (con desbordamiento de 32 bits); ninguna instrucción del cuerpo
escribe el contador y el cuerpo no tiene `CALL`; la etiqueta de inicio solo se
referencia desde el salto de retorno, y cada etiqueta del cuerpo solo desde
dentro (los saltos fuera del cuerpo, para `break` y `return`, se conservan; las
etiquetas de cada copia se renombran para que sigan siendo únicas); `Rc`, el
registro de la prueba, se recrea (`MOV Rc, 1` al inicio de cada copia,
`MOV Rc, 0` en la salida normal) cuando la vida de registros muestra que alguien
lo lee. Máximo 16 iteraciones y 96 instrucciones en total; los bucles anidados se
desenrollan de dentro hacia fuera. Se ejecuta una vez, tras el plegado de
constantes y antes de `loop-invert`; forma parte de `-O3` (el código crece; `-Os`
la deja fuera) y `-floop-unroll` la activa por separado.

### Plegado del Índice en Bucles (`loop-index`)

El código con arreglos direcciona elementos como `base + i`. Cuando el
contador de un bucle contado solo se usa para formar direcciones de una misma
base, esa base se pliega en el propio contador, sin registro extra:

```vircon32
; ANTES                           ; DESPUÉS
    MOV R4, 0                         MOV R4, 0
__for_1_start:                        IADD R4, global_arr       ; una vez
    MOV R0, R4                    __for_1_start:
    ILT R0, 64                        MOV R0, R4
    JF  R0, __for_1_end               ILT R0, 164               ; 64 + global_arr
    MOV R1, global_arr                JF  R0, __for_1_end
    IADD R1, R4                       MOV R1, R4                ; la dirección es el contador
    MOV R2, [R1]                      MOV R2, [R1]
    ...                               ...
```

Una instrucción menos por uso e iteración, a cambio de una instrucción una sola
vez (y las pasadas de limpieza a menudo reducen `MOV R1, R4 / MOV R2, [R1]` a
`MOV R2, [R4]`). Condiciones: toda otra mención del contador es la segunda
mitad de un par adyacente `MOV Rt, BASE / IADD Rt, Ri` de esa misma base (un
número o un `%define` que se resuelva en uno); la cota es un inmediato (se
desplaza por la base en tiempo de compilación); el cuerpo no tiene `CALL`; el
contador está muerto en la etiqueta final, en cada salto hacia fuera y en cada
`RET`; y a la etiqueta de inicio solo se llega por continuación. Se ejecuta una
vez, tras `loop-unroll` y antes de `loop-invert`; forma parte de `-O3`, y
`-floop-index` la activa por separado.

### Desenrollado Parcial de Bucles (`loop-unroll-partial`)

Un bucle contado cuyo número de iteraciones **no** se conoce en compilación
sigue pagando la prueba y el salto de retorno en cada iteración. Esta pasada
ejecuta K iteraciones (4, o 2 si el cuerpo es grande) por vuelta de un nuevo
bucle principal, tras una sola guarda que comprueba que las K pasarán la prueba,
y conserva el bucle original para terminar las 0..K-1 iteraciones restantes:

```vircon32
; DESPUÉS (K = 4)
__v32opt_unroll_1:
    MOV R0, [BP+2]                    ; la cota n
    ISUB R0, 3                        ; n - (K-1)*paso
    IGT  R0, R4                       ; i < n - 3  <=>  las 4 iteraciones siguientes pasan
    JF   R0, __for_1_start            ; si no: el bucle del resto
    ...cuerpo...  IADD R4, 1          ; cuatro copias
    ...
    JMP __v32opt_unroll_1
__for_1_start:                        ; el bucle original, ahora el del resto
    MOV R0, R4
    MOV R1, [BP+2]
    ILT R0, R1
    JF  R0, __for_1_end
    ...
```

De cada 4 iteraciones se eliminan 3 pruebas y 3 saltos de retorno (`loop-invert`
invierte después también el nuevo bucle principal). La guarda usa solo el
registro de la propia prueba: una cota inmediata se desplaza en compilación
(`ILT Rc, X-(K-1)*paso`); una cota en registro o posición de marco usa
`MOV Rc, cota / ISUB Rc, (K-1)*paso / I<espejo> Rc, Ri`. Condiciones: la
comparación concuerda con el sentido del paso (`ILT`/`ILE` con paso positivo,
`IGT`/`IGE` con negativo; `INE` se deja); la cota no cambia dentro del cuerpo
(inmediata; registro que el cuerpo no escribe nunca; posición `[BP+N]` que
ninguna instrucción del cuerpo escribe, en una función cuya dirección de marco
nunca escapa); el cuerpo no tiene `CALL`, no escribe el contador salvo en su paso
y tiene como máximo 24 instrucciones; los registros temporales de la prueba están
muertos a la entrada del cuerpo, en la etiqueta final y en cada salto hacia
fuera; las etiquetas del cuerpo se referencian solo desde dentro y reciben
nombres nuevos en cada copia. (Una cota en tiempo de ejecución a menos de
`(K-1)*|paso|` del límite de 32 bits desbordaría; ninguna cota real lo está.) Se
ejecuta tras `loop-unroll` y `loop-index`, antes de `loop-invert`; forma parte
de `-O3`, y `-floop-unroll-partial` la activa por separado.

### Reducción de Fuerza de Punteros (`loop-strength`)

`loop-index` pliega una base constante en el contador, pero se rinde cuando el
límite no es un inmediato o el contador se usa también como valor. Esta pasada
toma esos bucles (y cualquier otro bucle contado que recalcule `base + K*i` en
cada iteración) con un segundo registro, un puntero que se fija una vez antes
del bucle y avanza con el contador:

```vircon32
; ANTES                           ; DESPUÉS
__for_1_start:                        MOV  R6, global_arr        ; una vez
    MOV R0, R4                        IADD R6, R4
    MOV R1, [BP+2]                __for_1_start:
    ILT R0, R1                        MOV R0, R4
    JF  R0, __for_1_end               MOV R1, [BP+2]
    MOV R1, global_arr                ILT R0, R1
    IADD R1, R4                       JF  R0, __for_1_end
    MOV R1, [R1]                      MOV R1, [R6]               ; la dirección
    IADD R5, R1                       IADD R5, R1
    IADD R5, R4                       IADD R5, R4                ; (el uso como valor)
    IADD R4, 1                        IADD R6, 1                 ; el paso del puntero
    JMP __for_1_start                 IADD R4, 1
__for_1_end:                          JMP __for_1_start
                                  __for_1_end:
```

En todo el bucle salvo entre los dos pasos, `R6 == global_arr + R4` (aritmética
de 32 bits con desbordamiento: exacta). Los grupos de dirección que sustituye:

| forma | instrucciones | sustituida por |
| --- | --- | --- |
| unitaria | `MOV Rt, BASE / IADD Rt, Ri` | `MOV Rt, Rp` |
| escalada | `MOV Rt, BASE / MOV Ru, Ri / IMUL Ru, K` (o `SHL`) `/ IADD Rt, Ru` | `MOV Rt, Rp` (el puntero avanza `K` por iteración) |
| de marco | `LEA Rt, [BP+off] / IADD Rt, Ri` | `MOV Rt, Rp` |
| con desplazamiento | `MOV Rt, BASE / MOV Ru, Ri / IADD Ru, c / IADD Rt, Ru` (`arr[i + c]`) | `MOV Rt, Rp`, con `c` plegado en el uso |

`BASE` es un inmediato (número, etiqueta, `%define`) o un registro que el bucle
nunca escribe. Cuando la instrucción siguiente solo usa `Rt` como base de un
operando de memoria y `Rt` muere ahí, el grupo se pliega en ella
(`MOV R1, [R6]`). Se toma un puntero cuando las instrucciones que ahorra por
iteración, menos su propio paso, son al menos una; como máximo dos punteros por
bucle.

El bucle se deja como está si no es un bucle contado de la forma que aceptan
`loop-index` y `loop-unroll-partial`; si tiene un `CALL`, un salto calculado o
una directiva en el cuerpo, o una instrucción volátil (`;@v`) en un grupo; si
escribe el contador fuera de su paso (o escribe `BP`, en la forma de marco); si
tiene una etiqueta a la que se salta desde fuera; si es frío en el perfil; o si
tiene un grupo cuyo registro temporal `Ru` se lee después, cuyo `K` es cero o
demasiado grande para un literal, o cuyo registro base es el contador o se
escribe en el bucle. La forma de marco necesita las líneas `;@fn ... escapes=`
de `v32cc --emit-hints`.

El registro puntero se elige como lo hace `promote-loops` (`R1`-`R10`, no
mencionado en el bucle, muerto a su inicio; bajo la ABI callee-save uno que la
función ya guarda, si no un `PUSH`/`POP` nuevo de `R4`-`R10`). El paso del
puntero va justo antes del paso del contador, de modo que `loop-unroll-partial`
y `loop-invert`, que se ejecutan después, siguen reconociendo el bucle: un
bucle con fuerza reducida se desenrolla e invierte como antes, con el paso del
puntero en cada copia. Se ejecuta una vez, tras `loop-index`; forma parte de
`-O3` (no de `-Os`), y `-floop-strength` la activa por separado;
`--trigger-max` cuenta una posición por bucle reescrito. El diseño está en
[doc/pointer-strength-reduction.md](doc/pointer-strength-reduction.md).


### Extracción de Código Invariante (`loop-hoist`)

Una cadena (un `MOV` o `LEA` a un registro y las operaciones que le siguen
sobre ese registro) cuyas entradas no cambian dentro de un bucle se calcula una
sola vez, delante del bucle:

```vircon32
; ANTES                              ; DESPUÉS
                                     MOV  R8, [BP+3]
                                     IMUL R8, 7
loop:  ...                           loop:  ...
       MOV  R2, [BP+3]
       IMUL R2, 7
       IADD R1, R2                          IADD R1, R8
       ...                                  ...
       JMP  loop                            JMP  loop
```

Las entradas son inmediatos, registros que el bucle no escribe y palabras
`[BP+n]` en un bucle que no escribe memoria. Solo se mueven operaciones que no
pueden fallar (lo que está delante del bucle se ejecuta aunque el cuerpo no se
ejecute nunca). El resultado queda en el registro de la cadena cuando es
seguro, y si no en un registro libre elegido con las reglas de `promote-loops`
(como mucho tres nuevos por bucle). Los bucles con `CALL`, un salto calculado,
una instrucción de bloque o una directiva no se tocan. Solo en `-O3`;
`-floop-hoist` la activa por sí sola; `--trigger-max` cuenta una unidad por
cadena. Se ejecuta después del desenrollado parcial: las cadenas idénticas de un
cuerpo desenrollado comparten un solo cálculo; el bucle de resto no se toca.


### Cargas Repetidas de Inmediatos (`peephole-repeat-imm`)

El desenrollado completo deja el mismo `MOV Rd, imm` al principio de cada copia
del cuerpo, con solo las etiquetas de las copias (ya sin referencias) en medio.
Un `MOV Rd, imm` se elimina cuando `Rd` ya contiene demostrablemente ese
inmediato:

```vircon32
; ANTES                           ; DESPUÉS
    MOV  R0, 0                        MOV  R0, 0
    MOV  [19], R0                     MOV  [19], R0
__for_3_continue_u1:              __for_3_continue_u1:
    MOV  R0, 0                        MOV  [20], R0
    MOV  [20], R0
```

Un recorrido hacia delante guarda, para cada `R0`-`R13`, el texto del inmediato
con que lo fijó por última vez un `MOV`. Un dato sobrevive al código lineal y a
las etiquetas que nada referencia (cualquier mención cuenta como referencia: un
salto, un `CALL`, `MOV R0, etiqueta`, una directiva de datos). Muere al escribir
el registro, en un `CALL`, en `MOVS`/`SETS`/`CMPS` (escriben `R11`-`R13` sin
nombrarlos), en una etiqueta referenciada, un `JMP` o `RET`, una directiva, y en
una instrucción volátil, que nunca se elimina. Los inmediatos se comparan por su
texto (`0` y `0x0` son distintos), flotantes y símbolos incluidos. Se ejecuta
con las demás pasadas locales y otra vez en la limpieza tras las pasadas de
bucles; forma parte solo de `-O3` (limpia tras `loop-unroll`; `-Os` la omite) y
`-fpeephole-repeat-imm` la activa por separado; `--trigger-max` cuenta una
posición por `MOV` eliminado.


### Lecturas de la Variable de Bucle (`lua-loop-var`)

`-L lua`, `-O2` y superior (`-flua-loop-var` / `-fno-lua-loop-var`). v32lua guarda
la variable visible `i` de `for i = a, b, s` en su propia palabra de marco y le
copia el contador oculto al principio de cada iteración. Cuando la línea
`;@loop kind=for` lleva `var=N` (el compilador promete que entre la etiqueta de
inicio y la de fin del bucle nada salvo esa copia escribe la palabra), la pasada lee
la posición del contador en su lugar y elimina la copia:

```vircon32
; ANTES                              ; DESPUÉS
start:  MOV Ra, [BP+c]               start:  MOV Ra, [BP+c]
        MOV Rk, Ra                           MOV Rk, Ra     ; (ahora muerta: peephole-dead-regs)
        ... JT Ra, end                       ... JT Ra, end
        MOV [BP+v], Rk                       ; (eliminada)
        ... MOV Rn, [BP+v] ...               ... MOV Rn, [BP+c] ...
        MOV [BP+c], Rs                       MOV [BP+c], Rs
        JMP start                            JMP start
```

Antes de creer `var=` comprueba que la cabecera tiene exactamente esa forma, que el
contador se escribe una vez, justo antes del salto de retorno, que toda otra mención
de la palabra es una carga simple, que nada salta al interior del bucle, que no se
toma ninguna dirección, que nada es volátil y que la palabra se escribe antes de
leerse en cada salida. Un bucle que no lo cumple conserva su copia, igual que la
salida de un v32lua que no escribe `var=`. Las reglas están en
[doc/hints.md](doc/hints.md).

### Comprobaciones de número en modo entero (`v32lua --int`)

`-L lua`, `-O1` y superior, dentro de `peephole-lua-checks`. En la salida de
`v32lua --int` (`;@hints ... num=int`) un valor es un número cuando, leído como
palabra con signo, vale como mucho `0x7EFFFFFF` (`math.maxinteger`); las
etiquetas ocupan `0x7F000000`-`0x7FFFFFFF`. Cada operando aritmético se comprueba
con

```vircon32
    MOV R0, R1 / AND R0, BOXED_TESTMASK / IEQ R0, NAN_VALUE / JF R0, ok
    ;@cold { MOV R0, R1 / CALL __arith_coerce / MOV R1, R0 ;@cold }
ok: ...
```

La pasada lleva un rango de valores para cada registro, palabra de marco y
palabra global seguidas, y borra la comprobación (y su bloque frío) cuando el
rango prueba un número: un inmediato entero, un valor ya comprobado, una copia,
un contador de `for` con `from=`, `to=` y `stepval=` en su línea de pista, la rama
de una comparación entera, o aritmética entera cuyo resultado no puede llegar a
las etiquetas (`AND R1, 0xFF`, la suma de dos valores pequeños, `IMOD` por una
constante, el 0 o 1 de una comparación). La CPU da la vuelta en la aritmética
entera (32 bits), así que un resultado que *podría* dar la vuelta hasta las
etiquetas conserva su comprobación: en `for i = 1, n do g = i + 1 ... end` la de
`g` se queda; en `for i = 1, 10` se va. Una comprobación cuyo bloque frío solo
convierte un valor ya convertido se quita en los dos modos.

`-fint-assume-no-tag-wrap` (desactivada en todos los niveles) le dice a la
pasada que la aritmética entera de este programa sobre números nunca sale de
`math.mininteger`..`math.maxinteger`; los resultados siguen siendo números y se
van más comprobaciones (Breakout con `-O3`: 303 comprobaciones, 289 con ella).
Déjala desactivada en un programa que desborda a propósito (hashes, generadores
de números aleatorios): allí un valor que diera la vuelta hasta las etiquetas se
saltaría su comprobación.

La salida de un v32lua anterior a 20261214-dev no lleva `num=int`; sus defines
(`BOXED_TESTMASK 0xFF000000`, `NAN_VALUE 0x7F000000`) la delatan, y `v32opt` la
trata como salida entera con un aviso. Con `num=int`, `lua-loop-var` también
acepta pruebas de salida enteras (`IGT`, `ILT`, `IGE`, `ILE`).

### Copias de Bucles sobre Tablas Globales (`lua-loop-version`)

`-L lua`, `-O3` (`-flua-loop-version` / `-fno-lua-loop-version`; desactivada en `-Os`).
v32lua comprueba una tabla en cada índice (`t[i]`), y una tabla global se vuelve a
cargar y comprobar en cada vuelta del bucle, porque una llamada o un almacenamiento
podrían haber cambiado la global. Cuando un bucle lee así tablas globales, la pasada
lo copia:

```vircon32
; delante del bucle, una vez
    MOV R1, [var_g] / AND R1, BOXED_DATA / IEQ R1, BOXED_TABLE / JF R1, orig  ; g contiene una tabla
    ; --int, bucle contado con índice i - 1: inicio >= 1 y límite - 1 < capacidad del array de g
    MOV R1, [BP-c] / ILT R1, 1 / JT R1, orig
    MOV R1, [var_g] / AND R1, BOXED_PAYLOAD / MOV R1, [R1] / AND R1, TABLE_ARRAYSIZE
    MOV R0, [BP-l] / ISUB R0, 1 / IGE R0, R1 / JT R0, orig
copy:  ... el bucle, sin las comprobaciones de tabla de g (ni su prueba de límites) ...
orig:  ... el bucle tal como era ...
```

La copia corre cuando las pruebas pasan, y el bucle original en otro caso. Donde el
bucle puede cambiar una de las palabras (un almacenamiento en ella, una llamada que
puede escribir globales), la copia salta al bucle original en ese punto, y desde ahí
las comprobaciones se hacen de nuevo. La pasada rechaza un bucle donde eso podría
ocurrir en su camino común antes de ahorrar una comprobación, y una palabra cuya
dirección toma el programa. Una global cuya dirección solo aparece como número (un
`%define` en su dirección) se pierde con cualquier almacenamiento a través de un
registro o de ese nombre. La prueba de límites solo se mueve para un índice que es el
contador menos una constante, con `counter=`, `limit=` y un `stepval=` positivo en la
línea `;@loop` y sin almacenamientos en la palabra del límite dentro del bucle; la
capacidad del array de v32lua solo crece. `loop-invert` también invierte las copias (con
su prueba de salida abajo).

Medido en `-O3` frente a `-O3 -fno-lua-loop-version`, con el mismo estado de juego:
ARCAVITA (`--int`, sesión de 4400 fotogramas) de 22,76% a 21,75% de CPU (-4,4% de
ciclos), colonia grande de 34,12% a 31,94%; Breakout, 3000 fotogramas, -3,6% de ciclos
en `--int` y -3,8% en float. El código crece alrededor de un 2-3%.

### Ajuste de las pasadas de bucles

Los límites de las pasadas de bucles son opciones de línea de órdenes
(`-f<nombre>=N`), de modo que cada programa pueda llevarse a su punto óptimo
(`testing/bench/bench.py --tune` automatiza la búsqueda):

| Ajuste | Por defecto | Significado |
| --- | --- | --- |
| `loop-unroll-max-trips=N` | 16 | máximo de iteraciones que `loop-unroll` elimina por completo |
| `loop-unroll-max-size=N` | 96 | máximo de instrucciones en un bucle desenrollado por completo |
| `loop-unroll-partial-factor=N` | 0 | copias por vuelta (2..8); 0 = 4, o 2 para cuerpos grandes |
| `loop-unroll-partial-max-body=N` | 24 | cuerpo más grande que se desenrolla parcialmente |
| `loop-unroll-partial-big-body=N` | 12 | por encima de esto el factor automático baja a 2 |
| `loop-unroll-partial-min-body=N` | 1 | cuerpo más pequeño que se desenrolla parcialmente |
| `loop-invert-max-test=N` | 8 | prueba de bucle más larga que `loop-invert` duplica |

Los valores se limitan a rangos razonables. Límites más bajos significan menos
crecimiento del código; más altos, más velocidad en los bucles largos.

### Pasadas de bucles guiadas por perfil (`--profile`)

El desenrollado cambia tamaño de código por velocidad, y que compense depende de
lo caliente que sea el bucle. Con un perfil medido `v32opt` deja de adivinar:

```bash
scripts/v32prof.py juego.asm -o juego.prof --frames 600     # lo ejecuta en v32sim y cuenta cada línea
v32opt juego.asm -O3 --profile juego.prof -o juegoOpt.asm      # dale al perfil el MISMO archivo
```

`v32prof.py` ensambla el programa con depuración, lo ejecuta sin pantalla en
`v32sim` (`--profile-out`, `--fixed-clock`, `--seed=1`, `--fixed-cycles`) y traslada
los contadores por dirección a las líneas del archivo. Para cada bucle, decide la
fracción de todas las instrucciones ejecutadas entre su etiqueta de inicio y su
salto de retorno:

* **caliente** (al menos `-fprofile-hot=PCT`, 2% por defecto): `loop-unroll` puede
  eliminar el doble de iteraciones y crecer el doble, y `loop-unroll-partial` usa el
  factor 8 (si es automático) y cuerpos el doble de grandes;
* **frío** (menos de `-fprofile-cold=PCT`, 0,1% por defecto): `loop-invert`,
  `loop-unroll` y `loop-unroll-partial` lo dejan igual, así que el código que rara vez
  se ejecuta sigue siendo pequeño;
* en otro caso rigen los límites habituales.

Un bucle creado por una pasada, o que el perfil no cubre, no cuenta como caliente
ni frío. Un perfil que no corresponde a la entrada (la mayoría de sus líneas no son
instrucciones) se avisa y se ignora. En la prueba de rendimiento primes, el `-O3`
guiado por perfil alcanza el recuento de ciclos del ajuste global de factor 8 con
cerca de un 10% menos de código (`testing/bench/bench.py --profile` lo ejecuta).
Requiere un `v32sim` con `--profile-out`.

---

## Promoción de Memoria a Registros (`-O2`)

El compilador de C de Vircon32 mantiene cada variable local en memoria
(`[BP-1]`, `[BP-2]`, ...) y pasa por un registro en cada uso. Tres pasadas
mueven los locales más usados a registros que no se usan para otra cosa
(`R1`-`R10`) durante el tramo de código en que es seguro. Por sí sola, esa
promoción cuesta los mismos ciclos (`MOV R0, [BP-2]` y `MOV R0, R4` tardan uno
cada una); lo que rinde es que las copias de registro que deja pueden cancelarlas
después las pasadas de `-O1` `peephole-copies` y `peephole-dead-regs`, y que un
registro ya no puede ser alias de un puntero como sí puede serlo una posición de
memoria.
Las tres forman parte de `-O2` (y por tanto de `-O3` y `-Os`); `-fno-promote-regs`,
`-fno-promote-leaf` y `-fno-promote-loops` dejan fuera la que se indique.

Las tres funcionan igual: eligen un local referenciado con suficiente frecuencia
en una región, reescriben cada referencia de la región a un registro y añaden la
carga (y, solo donde la copia en memoria aún pueda observarse, el
almacenamiento) en los bordes de la región.

### Promoción de Posiciones de Pila (`promote-leaf` / `promote-regs`)

* `promote-leaf` trabaja sobre **funciones hoja** completas (sin `CALL`):
  la carga va justo tras el prólogo (`MOV BP, SP` / `ISUB SP, N` / guardados).

* `promote-regs` aplica la misma lógica a funciones ordinarias, por separado
  en cada tramo sin `CALL` (antes del primer `CALL`, entre llamadas, tras el
  último), y solo donde ese tramo tiene una sola entrada y una sola salida.
  Un local escrito en un tramo se guarda justo antes del `CALL` que lo
  termina, si algo lo lee después.

```vircon32
; ANTES                       ; DESPUÉS (promote-regs, luego la limpieza de -O1)
__function_f:                 __function_f:
    ...                           ...
    CALL __function_g             CALL __function_g
    MOV R0, [BP-1]                MOV R4, [BP-1]       ; (carga una vez, tras el CALL)
    IADD R0, R1                   IADD R4, R1          ; (las copias se anulan)
    MOV [BP-1], R0
    MOV R0, [BP-1]                MOV R0, R4
    IMUL R0, 2                    IMUL R0, 2
    MOV [BP-1], R0
```

Antes de `RET` no se guarda nada: el marco está muerto en cuanto la función
retorna, y ningún puntero puede apuntar a él (véase más abajo).

### Promoción a Registros Invariante en Bucles (`promote-loops`)

Actúa sobre bucles sin `CALL` (`__for_N_start`, `__while_N_start`, ...) y
promueve los locales referenciados dentro del cuerpo: la carga va delante de la
etiqueta de cabecera del bucle (un preheader real, que se ejecuta una vez) y el
almacenamiento justo tras su etiqueta de salida. Cualquiera de los dos se omite
cuando no puede importar: no hay carga cuando todo camino por el bucle escribe el
registro antes de leerlo, ni almacenamiento cuando nada fuera del bucle lee la
posición (un contador de `for` que después está muerto) -- salvo que el bucle esté
dentro de otro, que vuelve a entrar en él y vuelve a leer la posición en el
preheader.

```vircon32
; ANTES                                  ; DESPUÉS
    MOV [BP-2], R0                           MOV [BP-2], R0
__for_1_start:                               MOV R4, [BP-2]       ; (preheader)
    MOV R0, [BP-2]                       __for_1_start:
    ...                                      MOV R0, R4
    MOV R0, [BP-2]                           ...
    IADD R0, 1                               IADD R4, 1           ; (tras la limpieza)
    MOV [BP-2], R0                           JMP __for_1_start
    JMP __for_1_start                    __for_1_end:
__for_1_end:                                 ...
    ...
```

Las referencias se ponderan por el anidamiento de bucles, así que cuando no hay
registros libres suficientes para todos los candidatos ganan las variables de los
bucles más internos. Un bucle que no se puede promover (contiene un `CALL`, un
`RET`, ...) se omite solo; los bucles anidados en él se siguen considerando.

*A través de llamadas:* un `CALL` directo en el bucle ya no lo corta si
su destino tiene una lista `;@fn F clobbers=` (v32lua escribe una para las rutinas
de ejecución que ha analizado, v32cc desde `-O1` para cada función que puede). La posición pasa a un registro fuera de los
registros del propio bucle y de las listas de los llamados, de modo que el valor
sobrevive a la llamada sin guardarse. Las llamadas mediante `__builtin_exec`
(funciones del usuario), mediante un registro y a una rutina sin lista siguen
bloqueando el bucle. `-fno-promote-loops-calls` desactiva esta parte;
`-fno-promote-loops` desactiva toda la pasada.
Las pasadas pueden hacer que una función escriba registros que su lista no
nombraba; cómo `v32opt` mantiene ciertas las listas (una comprobación al final y,
si un llamador contaba con una lista rota, una nueva ejecución con
`--clobbers-ignore=F`; `-fclobbers-strict`, `-fno-clobbers-hints`) está en
[doc/hints.md](doc/hints.md#keeping-clobbers-lists-true) (en inglés).

### Convención de llamada: ¿de quién son los registros?

Un local promovido necesita un registro, y los registros son de alguien.
El **compilador de C estándar de Vircon32 es callee-save**: una función guarda
con `PUSH` cada registro que usa (`R1` en adelante) justo después de `ISUB SP, N`
y los restaura con `POP` antes de `MOV SP, BP`, porque sus llamadores mantienen
temporales vivos en `R1`, `R2`, ... a través de un `CALL` -- una expresión como
`h(f(1), f(2)) + f(3) * (f(4) + ...)` mantiene hasta ocho resultados parciales en
registros a través de llamadas. Un local promovido a un registro que la función
nunca guardó destruiría en silencio el valor del llamador (una versión anterior de
estas pasadas hizo exactamente eso con programas compilados por el compilador
estándar). Por tanto, fuera de `-L lua`:

* un registro que la función ya guarda se usa gratis;
* si no, la pasada añade un `PUSH` tras los existentes y un `POP` antes de los
  existentes en **cada** salida -- si toda salida es un epílogo reconocible
  `MOV SP, BP / POP BP / RET` y nada salta fuera de la función; y solo cuando las
  referencias justifican las 2 instrucciones extra por llamada (`R4`-`R10`;
  `R2`/`R3` se quedan fuera); el guardado nuevo se rechaza cuando un operando
  `[SP+k]` de la función puede alcanzarlo: un `PUSH` nuevo toma la palabra de la
  cima de la pila, donde caen los almacenamientos de argumentos `MOV [SP+k], x` de
  la propia función cuando un solo `ISUB SP, N` reserva juntos locales y argumentos
  de salida (salida de v32cc leída como callee-save, código escrito a mano), y el
  `POP` del epílogo devolvería el argumento al llamador. El segundo `ISUB` del
  compilador estándar para el área de argumentos no se ve afectado;
* si ninguna de las dos cosas es posible, el local se queda en memoria.

`-L lua` es **caller-save** (v32lua vuelca a memoria alrededor de las llamadas y
sus llamados sobrescriben registros libremente; `R0`, `R2` y `R3` devuelven
valores), así que no hace falta guardar nada.
v32cc, que también sobrescribe libremente, lo indica con `;@hints 1 abi=caller-save`
desde `-O1`; sin esa cabecera se trata como el compilador estándar: un par push/pop
innecesario, pero nunca un resultado erróneo.

### Qué mantiene una posición en memoria

Estas comprobaciones miran **toda la función**, no solo la región que se
promueve: un puntero creado antes de un bucle puede ser alias de una posición
dentro de él igual que uno creado dentro.

* La dirección del marco escapa: `MOV R1, BP`, `LEA R1, [BP-N]` (tomar la
  dirección de un local, una estructura, un array), `IADD R1, BP`, ... Igual
  para cualquier cosa que copie `SP` fuera (`MOV R1, SP`, `LEA R1, [SP+N]`).
* No hay prólogo `MOV BP, SP` (el código escrito a mano o `naked` no tiene un
  marco propio cuyas posiciones promover).
* Un tramo o bucle en el que algo entra o del que algo sale saltando: un salto
  desde fuera a una etiqueta interior (un `goto` al cuerpo de un bucle, o a la
  etiqueta de salida del bucle), o desde dentro a algún punto que se saltaría el
  almacenamiento.
* Los parámetros (`[BP+N]`) nunca se promueven: una copia de uno cuesta una carga
  y no ahorra nada.

### Elección del registro

Solo se usa un registro cuando es **demostrablemente libre**: no aparece en la
región, y la consulta de vida que tiene en cuenta el flujo de control y que usa
`peephole-zero-test` (`liveness.c`) muestra que no se lee antes de reescribirse
en ningún camino desde la carga. `R11`-`R13` hacen también de operandos
implícitos de `MOVS`/`SETS`/`CMPS` y nunca se usan.

### Qué esperar

Sobre unos 190 programas de prueba generados por compilador ejecutados en el
simulador (con muchos bucles y llamadas, y locales con la dirección tomada; ~175
más mediante el compilador estándar), ciclos / tamaño de código frente a `-O0`:

| | v32cc | `compile` estándar |
| --- | --- | --- |
| `-O2` antes de las pasadas de promoción y la limpieza de copias | -1,6% / -3,1% | -1,6% / -5,6% |
| `-O1` (ahora con la limpieza) | -3,4% / -3,8% | -3,0% / -6,1% |
| `-O2` | -6,9% / -6,0% | -4,9% / -14,5% |
| `-O3` | -7,9% / -6,0% | -7,0% / -14,4% |

La mayor parte de la ganancia de `-O2` sobre `-O1` es la promoción; algunos
programas ganan hasta un 30%. `-d` marca cada carga y almacenamiento que añade
una pasada (`; [DEBUG promote-regs] ...`), y `--trigger-max` cuenta una posición
por variable promovida, de modo que un fallo de compilación sospechado se puede
biseccionar como en cualquier otra pasada.

---

## Visualización del CFG

### Exportar Grafos de Flujo de Control

Puedes generar diagramas visuales del grafo de flujo de control de tu
ensamblador con el parámetro `--dot`:

```bash
v32opt game.asm -O2 --dot cfg.dot
dot -Tpng cfg.dot -o cfg.png
```

Esto exporta bloques, etiquetas, listas de instrucciones y aristas de
ramificación dirigidas (cubriendo las caídas a la instrucción siguiente,
los saltos incondicionales, las ramas condicionales (`JT`/`JF`) y las
llamadas) en formato estándar de Graphviz.

---

## Salvaguardas de Seguridad y Corrección

Para evitar que las optimizaciones alteren la semántica del programa o
rompan comportamientos en casos límite, el optimizador impone
comprobaciones estructurales de seguridad estrictas:

* **Preservación de los literales de coma flotante:** Los inmediatos de
coma flotante (p. ej., `0.500000`) se distinguen explícitamente de los
inmediatos enteros. Las pasadas de seguimiento de constantes tratan los
literales de coma flotante como desconocidos (`VAL_BOTTOM`) en lugar de
interpretarlos como `0` enteros. Esto evita que el plegado de constantes
corrompa en silencio argumentos de coma flotante (como los volúmenes de
los canales de audio o los cálculos de física).

* **Rango de los literales:** Todo plegado de constantes se calcula con
precisión ampliada y se abandona si el resultado no cabe en un literal de
32 bits que acepte el ensamblador de Vircon32, así que una cadena de
`IMUL`/`IADD` que se desborda se deja tal como está escrita en lugar de
producir un inmediato fuera de rango.

* **Las directivas nunca se borran:** Ninguna pasada elimina una
directiva del ensamblador (`%define`, `%include`, datos
`integer`/`float`/`string`/`pointer`/`datafile`), aunque esté dentro de un
tramo de código muerto que se esté eliminando. Una línea puede tener
cualquier longitud: el texto de cada línea se conserva entero (un literal
`string` largo, o una tabla `pointer` con cientos de funciones, es una sola
línea), y DCE lee una línea `pointer` completa, de modo que una función
nombrada solo al final de ella se conserva igualmente.

* **Protección de cargas autorreferenciales:** La eliminación de
movimientos redundantes examina a fondo las cargas indirectas de memoria.
Instrucciones textualmente idénticas como `MOV R1, [R1]` seguida de un
segundo `MOV R1, [R1]` se reconocen como un encadenamiento de
desreferencias de punteros y no como duplicados, lo que garantiza que las
búsquedas de puntero a puntero se evalúen correctamente.

* **Salvaguardas ante la toma de direcciones:** Las pasadas de promoción
a registros buscan en la función entera (no solo en el bucle o tramo que
se promueve) cálculos de direcciones de pila (p. ej., `IADD R1, BP`,
`LEA R1, [BP-N]`, `MOV R1, SP`). Si la dirección de memoria de una
variable local se calcula dinámicamente o se toma en cualquier punto de
ella, la promoción se cancela automáticamente para esa función, para
garantizar la seguridad de la memoria y evitar errores de solapamiento
(aliasing). La elección del registro se apoya en una demostración de vida
de registros (véase
[Promoción de Memoria a Registros](#promoción-de-memoria-a-registros--o2)).

* **Reescritura de la pila en la inserción en línea:** Cuando se insertan
en línea funciones hoja, las lecturas de parámetros que acceden a
`[BP+N]` (con `N >= 2`) se reescriben dinámicamente como `[SP+(N-2)]` en
el punto de llamada. Esto permite insertar los cuerpos de las funciones
llamadas sin corromper los marcos de pila de quien llama ni necesitar un
puntero de marco dedicado.

* **Estas salvaguardas no son exhaustivas.** Las pasadas de ventana
modelan ahora las instrucciones de lectura-modificación-escritura en
memoria (`IADD [R1+0], 5`), los almacenamientos solapados a través de
registros base distintos y las operaciones de memoria dinámica
`MOVS`/`SETS`/`CMPS`, y `CALL`/`RET` se tratan como movimientos de SP (el
apilado y desapilado de la dirección de retorno por hardware). Las
limitaciones conocidas que quedan se registran en el archivo `ISSUES` (en
particular: la eliminación de código inalcanzable no intenta razonar
sobre destinos de salto calculados — `JMP R0` / `JMP 0x1000` — y la
heurística del sufijo `_return:` de DCE puede confundir una función real
cuyo nombre termine casualmente en `_return`). Verifica siempre la salida
optimizada construyéndola y ejecutándola junto a la original.

---

## Opciones de Diagnóstico y Depuración

Al trabajar con bases de código complejas o al aislar problemas en tiempo
de ejecución causados por transformaciones agresivas, usa las siguientes
opciones de diagnóstico para controlar el comportamiento del optimizador:

* **`-finline-max=N`**

Limita el tamaño de una función que todavía se considera insertable en
línea, en instrucciones del cuerpo: cualquier función cuyo cuerpo lineal
tenga más de `N` instrucciones nunca se inserta en línea. El valor se
limita al intervalo `0..32` (la capacidad de la tabla de candidatas).

*(Por defecto: `8`).*

* **`-finline-call-limit=N`**

Limita a `N` el número total de llamadas `CALL` insertadas en línea en
toda la ejecución (evaluadas en el orden del archivo). Ajustando este
número puedes hacer una bisección de las llamadas insertadas para aislar
errores que solo aparecen en ejecución.

*(Por defecto: `-1`, es decir, sin límite).*

* **`-finline-exclude=NOMBRE`**

Excluye funciones concretas de la inserción en línea. Admite una lista
de nombres de etiquetas separados por comas.

*(Ejemplo: `-finline-exclude=__function_play_audio,__function_update_physics`).*

* **`-fmax-passes=N`**

Limita el motor iterativo de optimización local a un máximo de `N`
pasadas (por defecto: `1000`).

* **`--trigger-max=N`**

Un presupuesto global de transformaciones compartido por TODAS las
pasadas activadas y por cada iteración de punto fijo: una vez aplicadas
`N` transformaciones en total (nodos eliminados, reescrituras en el
sitio, cargas/almacenamientos insertados), todo candidato posterior se
deja intacto, como si nunca hubiera coincidido. Omítela (o pasa un `N`
negativo) para no tener límite. Es la herramienta principal para
localizar por bisección una compilación errónea: vuelve a ejecutar con
valores crecientes de `N` hasta que la salida se rompa — la `N`-ésima
transformación aplicada, contadas en el orden en que `v32opt` las hace
(pasada tras pasada, ronda tras ronda; en el orden del programa solo
dentro de una pasada), es la que hay que examinar. Combínala con `-d` para que el
culpable aparezca nombrado en el propio archivo de salida, y con `-v` para
obtener un informe final de cuántas transformaciones se usaron.

---

## Publicación de versiones (sellado de versión)

La versión está en un único lugar: el `#define` `VERSION` de
`inc/v32opt.h` (el mismo esquema `AAAAMMDD-estado` que `v32lua` y
`v32c++`, p. ej. `20261002-dev`, `20261015-release`). `v32opt --version`
la imprime, la compilación con CMake la lee al configurar (para los
nombres de los paquetes), y `make version` la sella en las páginas de
manual:

```bash
# tras editar el #define a mano:
$ make version

# o deja que make edite también inc/v32opt.h:
$ make version VERSION=20261015-release

# después recompila, para que el binario muestre la nueva versión
$ make
```

`make version` imprime la versión y las líneas que mantiene: el
`#define` de la cabecera y la línea `.TH` de cada página de manual
(inglés, español y francés), que también recibe el mes y el año actuales,
en el idioma de esa página.
