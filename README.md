# MiniLS — Explorador de Archivos en Linux (INF-325 · Sistemas Operativos)

Herramienta de consola escrita en C11 y POSIX.1-2008 para Linux que inspecciona directorios, permisos, propietarios, enlaces duros, enlaces simbólicos e i-nodos consultando directamente las llamadas e interfaces del sistema operativo (`opendir`, `readdir`, `closedir`, `lstat`, `readlink`, `localtime_r`, `strftime`), sin invocar comandos externos.

---

## 1. Estructura del proyecto

| Archivo | Descripción |
| :--- | :--- |
| `minils.c` | Código fuente completo en C11/POSIX, documentado paso a paso para compilar y ejecutar en cualquier distribución Linux. |
| `preparar_pruebas.sh` | Script oficial suministrado por la cátedra para generar el escenario de pruebas temporal. |
| `ejecutar_pruebas.sh` | Script automatizado que compila `minils`, invoca `preparar_pruebas.sh`, ejecuta los 14 casos de prueba, contrasta resultados contra `stat` y limpia el entorno. |
| `informe_minils.pdf` | Informe técnico (explicación del diseño, tabla de pruebas ejecutadas y respuestas a las 4 preguntas conceptuales). |
| `README.md` | Guía de compilación, uso, opciones y pruebas en Linux. |

---

## 2. Compilación exacta en Linux

Abre una terminal en el directorio del proyecto sobre cualquier máquina Linux (Ubuntu, Debian, Fedora, Arch Linux, Linux Mint o WSL2) y ejecuta el comando exacto solicitado en la especificación:

```bash
gcc -std=c11 -D_POSIX_C_SOURCE=200809L minils.c -o minils
```

Para verificar además que no produce ninguna advertencia del compilador:

```bash
gcc -std=c11 -D_POSIX_C_SOURCE=200809L -Wall -Wextra -Werror -pedantic minils.c -o minils
```

> **Nota para usuarios nuevos en Linux:** Si tu distribución aún no tiene `gcc` instalado, puedes instalarlo en Ubuntu/Debian con `sudo apt update && sudo apt install build-essential`.

---

## 3. Sintaxis y opciones

```text
./minils [--recursivo] [--tipo f|d|l] [--min-tamano N] [--orden nombre|tamano] RUTA
./minils --ayuda
```

| Opción | Comportamiento |
| :--- | :--- |
| *(Sin opciones)* | Lista el contenido inmediato de `RUTA` ordenado ascendentemente por ruta (`strcmp`). |
| `--recursivo` | Desciende recursivamente solo en directorios reales (`S_ISDIR` sobre `lstat`). Nunca sigue enlaces simbólicos. |
| `--tipo f\|d\|l` | Muestra únicamente archivos regulares (`f`), directorios (`d`) o enlaces simbólicos (`l`). No impide el descenso recursivo. |
| `--min-tamano N` | Muestra únicamente entradas con `st_size >= N` bytes (`N` entero no negativo validado con `strtoumax`). |
| `--orden nombre` | Ordena la salida por ruta ascendente usando `strcmp` (comportamiento predeterminado). |
| `--orden tamano` | Ordena la salida por `st_size` descendente y resuelve empates por ruta ascendente. |
| `--ayuda` | Muestra la guía de uso en consola y finaliza con código `0`. |

---

## 4. Ejemplos de uso paso a paso

### 4.1. Crear el escenario de prueba (como usuario normal, sin `sudo`)

```bash
LAB=$(sh preparar_pruebas.sh)
echo "Escenario creado en: $LAB"
```

### 4.2. Consultas de ejemplo

```bash
# 1. Mostrar ayuda
./minils --ayuda

# 2. Listado inmediato del directorio (incluye ocultos y nombres con espacios; omite . y ..)
./minils "$LAB"

# 3. Recorrido recursivo (encuentra sub/nota.txt y reporta sin_acceso por stderr)
./minils --recursivo "$LAB"

# 4. Combinar recursividad, filtro de tipo regular y tamaño mínimo de 1024 bytes
./minils --recursivo --tipo f --min-tamano 1024 "$LAB"

# 5. Ordenar por tamaño descendente (desempate por ruta ascendente)
./minils --orden tamano "$LAB"

# 6. Listar exclusivamente enlaces simbólicos y sus destinos obtenidos con readlink()
./minils --tipo l "$LAB"

# 7. Inspeccionar un archivo o un enlace puntual directamente
./minils "$LAB/pequeno.txt"
./minils "$LAB/dir_enlazado"
```

### 4.3. Restaurar permisos y limpiar el escenario manual

```bash
chmod 700 "$LAB/sin_acceso"
rm -rf "$LAB"
```

---

## 5. Ejecución automatizada de toda la batería de pruebas

Para compilar el programa, crear el escenario, ejecutar las 14 pruebas de verificación (incluyendo comparación directa con `stat`, enlaces duros, enlaces rotos/ciclos, directorio sin permisos, tubería FIFO tipo `o` y validación de argumentos inválidos) y limpiar los archivos temporales en un solo paso:

```bash
sh ejecutar_pruebas.sh
```
