/*
 * ============================================================================
 * INF-325 - Sistemas Operativos
 * Trabajo práctico: Explorador de archivos en Linux (MiniLS)
 * Archivo: minils.c
 * ============================================================================
 *
 * GUÍA RÁPIDA PARA COMPILAR Y EJECUTAR EN TU PROPIA MÁQUINA (LINUX)
 * ----------------------------------------------------------------------------
 * 1. Requisitos previos:
 *    Necesitas un entorno Linux (Ubuntu, Debian, Fedora, Arch, Mint o WSL2)
 *    con el compilador GCC y las cabeceras estándar de C instaladas.
 *    - En Ubuntu/Debian: sudo apt update && sudo apt install build-essential
 *    - En Fedora:        sudo dnf install gcc glibc-devel
 *    - En Arch Linux:    sudo pacman -S base-devel
 *
 * 2. Compilación exacta solicitada en el enunciado:
 *    Abre una terminal en la carpeta donde está este archivo y ejecuta:
 *
 *        gcc -std=c11 -D_POSIX_C_SOURCE=200809L minils.c -o minils
 *
 *    (Opcionalmente puedes añadir -Wall -Wextra -pedantic para comprobar que
 *    compila limpio sin ninguna advertencia).
 *
 * 3. Preparar el escenario de pruebas oficial:
 *    Asegúrate de ejecutar esto como usuario normal (NO uses sudo/root, para
 *    que la prueba de directorio sin permisos funcione como se espera):
 *
 *        sh preparar_pruebas.sh
 *
 *    El comando anterior imprimirá el nombre de la carpeta creada, por ejemplo:
 *    ./minils_pruebas.Ab12Cd
 *
 * 4. Ejemplos de ejecución en Linux:
 *     Mostrar ayuda:
 *        ./minils --ayuda
 *
 *    Listado básico inmediato (ordenado por ruta ascendente):
 *        ./minils ./minils_pruebas.Ab12Cd
 *
 *    Recorrido recursivo (incluye subdirectorios reales, sin seguir enlaces):
 *        ./minils --recursivo ./minils_pruebas.Ab12Cd
 *
 *    Combinar filtros (solo archivos regulares de al menos 1024 bytes):
 *        ./minils --recursivo --tipo f --min-tamano 1024 ./minils_pruebas.Ab12Cd
 *
 *    Ordenar por tamaño descendente (desempate por ruta ascendente):
 *        ./minils --orden tamano ./minils_pruebas.Ab12Cd
 *
 *    Filtrar únicamente enlaces simbólicos:
 *        ./minils --tipo l ./minils_pruebas.Ab12Cd
 *
 *    También puedes ejecutar la batería completa de pruebas automatizadas con:
 *        sh ejecutar_pruebas.sh
 *
 * 5. Limpieza tras las pruebas:
 *    El script preparar_pruebas.sh deja un subdirectorio con permisos 000
 *    (sin_acceso). Para restaurar permisos y poder borrar la carpeta de prueba:
 *
 *        chmod 700 ./minils_pruebas.Ab12Cd/sin_acceso
 *        rm -rf ./minils_pruebas.Ab12Cd
 * ============================================================================
 */

/*
 * Macro de características POSIX.1-2008 necesaria en Linux para exponer
 * funciones como lstat(), readlink() y localtime_r() bajo -std=c11.
 * Se protege con #ifndef para evitar advertencias de redefinición cuando se
 * compila con la bandera -D_POSIX_C_SOURCE=200809L en la línea de comandos.
 */
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <inttypes.h>
#include <limits.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>

/* ============================================================================
 * ESTRUCTURAS DE DATOS Y TIPOS
 * ============================================================================ */

/* Modos de ordenamiento admitidos por la opción --orden */
typedef enum {
    ORDEN_NOMBRE = 0, /* Orden ascendente por ruta (comparación strcmp) */
    ORDEN_TAMANO = 1  /* Orden descendente por st_size; empate por ruta ascendente */
} ModoOrden;

/* Configuración leída desde los argumentos de la línea de comandos (argc/argv) */
typedef struct {
    bool mostrar_ayuda;        /* true si se invocó --ayuda */
    bool recursivo;            /* true si se activó --recursivo */
    bool filtrar_tipo;         /* true si se especificó --tipo */
    char tipo_buscado;         /* 'f', 'd' o 'l' cuando filtrar_tipo es true */
    bool filtrar_tamano;       /* true si se especificó --min-tamano */
    uintmax_t min_tamano;      /* Umbral mínimo de bytes (entero no negativo) */
    ModoOrden orden;           /* Criterio de ordenación de la salida */
    const char *ruta_inicial;  /* Ruta objetivo recibida por argumento posicional */
} Opciones;

/* Metadatos recolectados para una entrada que cumple los filtros activos */
typedef struct {
    char tipo;                 /* 'f': regular, 'd': directorio, 'l': enlace, 'o': otro */
    char permisos[10];         /* Nueve bits básicos rwx + terminador '\0' */
    uintmax_t uid;             /* Identificador numérico del propietario (st_uid) */
    uintmax_t gid;             /* Identificador numérico del grupo (st_gid) */
    uintmax_t inodo;           /* Número de i-nodo obtenido con lstat (st_ino) */
    uintmax_t enlaces;         /* Cantidad de enlaces duros (st_nlink) */
    intmax_t tamano;           /* Tamaño lógico en bytes (st_size) */
    char modificacion[20];     /* Fecha/hora local "AAAA-MM-DD HH:MM:SS" */
    char *ruta;                /* Ruta completa respecto de la ruta recibida */
    char *destino_enlace;      /* Destino textual de readlink() si tipo == 'l', o NULL */
} EntradaInfo;

/* Arreglo dinámico para almacenar todas las entradas mostrables antes de ordenar */
typedef struct {
    EntradaInfo *datos;        /* Puntero al bloque contiguo de entradas */
    size_t cantidad;           /* Número actual de entradas almacenadas */
    size_t capacidad;          /* Capacidad actual reservada en memoria */
} ListaEntradas;

/* ============================================================================
 * FUNCIONES AUXILIARES DE MEMORIA Y CADENAS
 * ============================================================================ */

/*
 * Duplica una cadena de caracteres en memoria dinámica (equivalente seguro a strdup).
 * Retorna NULL si falla la reserva de memoria.
 */
static char *duplicar_cadena(const char *origen) {
    size_t longitud = strlen(origen) + 1;
    char *copia = (char *)malloc(longitud);
    if (copia != NULL) {
        memcpy(copia, origen, longitud);
    }
    return copia;
}

/*
 * Construye dinámicamente la ruta de una entrada hija uniendo el directorio
 * padre y el nombre de la entrada con '/'. Evita barras duplicadas si la ruta
 * base ya termina en '/' (por ejemplo "/" o "./datos/").
 */
static char *construir_ruta_hija(const char *base, const char *nombre) {
    size_t len_base = strlen(base);
    size_t len_nombre = strlen(nombre);

    /*
     * Si la ruta base tiene barras finales redundantes (y no es la raíz "/"),
     * ajustamos la longitud efectiva para no generar "./datos//archivo".
     */
    while (len_base > 1 && base[len_base - 1] == '/') {
        len_base--;
    }

    bool necesita_barra = (len_base == 0 || base[len_base - 1] != '/');
    size_t total = len_base + (necesita_barra ? 1 : 0) + len_nombre + 1;

    char *resultado = (char *)malloc(total);
    if (resultado == NULL) {
        return NULL;
    }

    int escritos;
    if (necesita_barra) {
        escritos = snprintf(resultado, total, "%.*s/%s", (int)len_base, base, nombre);
    } else {
        escritos = snprintf(resultado, total, "%.*s%s", (int)len_base, base, nombre);
    }

    if (escritos < 0 || (size_t)escritos >= total) {
        free(resultado);
        return NULL;
    }

    return resultado;
}

/* Inicializa una lista dinámica vacía de entradas */
static void inicializar_lista(ListaEntradas *lista) {
    lista->datos = NULL;
    lista->cantidad = 0;
    lista->capacidad = 0;
}

/* Libera toda la memoria dinámica asociada a una EntradaInfo individual */
static void liberar_entrada(EntradaInfo *entrada) {
    if (entrada != NULL) {
        free(entrada->ruta);
        free(entrada->destino_enlace);
        entrada->ruta = NULL;
        entrada->destino_enlace = NULL;
    }
}

/* Libera todas las entradas almacenadas y el arreglo dinámico principal */
static void liberar_lista(ListaEntradas *lista) {
    if (lista == NULL) {
        return;
    }
    for (size_t i = 0; i < lista->cantidad; i++) {
        liberar_entrada(&lista->datos[i]);
    }
    free(lista->datos);
    lista->datos = NULL;
    lista->cantidad = 0;
    lista->capacidad = 0;
}

/* Agrega una nueva entrada al arreglo dinámico, expandiendo con realloc si hace falta */
static bool agregar_entrada(ListaEntradas *lista, const EntradaInfo *nueva) {
    if (lista->cantidad == lista->capacidad) {
        size_t nueva_cap = (lista->capacidad == 0) ? 32 : lista->capacidad * 2;
        EntradaInfo *nuevo_bloque = (EntradaInfo *)realloc(
            lista->datos, nueva_cap * sizeof(EntradaInfo)
        );
        if (nuevo_bloque == NULL) {
            return false;
        }
        lista->datos = nuevo_bloque;
        lista->capacidad = nueva_cap;
    }

    lista->datos[lista->cantidad] = *nueva;
    lista->cantidad++;
    return true;
}

/* ============================================================================
 * INSPECCIÓN DE METADATOS DEL SISTEMA DE ARCHIVOS (LINUX / POSIX)
 * ============================================================================ */

/*
 * Clasifica el tipo de archivo a partir de st_mode obtenido con lstat():
 *   'f' -> archivo regular (S_ISREG)
 *   'd' -> directorio      (S_ISDIR)
 *   'l' -> enlace simbólico(S_ISLNK)
 *   'o' -> otro tipo (FIFO, socket, dispositivo de bloques o caracteres, etc.)
 */
static char obtener_tipo_entrada(mode_t modo) {
    if (S_ISREG(modo)) {
        return 'f';
    }
    if (S_ISDIR(modo)) {
        return 'd';
    }
    if (S_ISLNK(modo)) {
        return 'l';
    }
    return 'o';
}

/*
 * Construye la representación textual de los 9 bits básicos de permisos rwx
 * para propietario (USR), grupo (GRP) y otros (OTH), p. ej. "rw-r-----".
 */
static void formatear_permisos(mode_t modo, char salida[10]) {
    salida[0] = (modo & S_IRUSR) ? 'r' : '-';
    salida[1] = (modo & S_IWUSR) ? 'w' : '-';
    salida[2] = (modo & S_IXUSR) ? 'x' : '-';
    salida[3] = (modo & S_IRGRP) ? 'r' : '-';
    salida[4] = (modo & S_IWGRP) ? 'w' : '-';
    salida[5] = (modo & S_IXGRP) ? 'x' : '-';
    salida[6] = (modo & S_IROTH) ? 'r' : '-';
    salida[7] = (modo & S_IWOTH) ? 'w' : '-';
    salida[8] = (modo & S_IXOTH) ? 'x' : '-';
    salida[9] = '\0';
}

/*
 * Convierte la marca de tiempo st_mtime a hora local usando localtime_r() y
 * strftime() con el formato obligatorio "AAAA-MM-DD HH:MM:SS".
 */
static void formatear_fecha_modificacion(time_t mtime, char salida[20]) {
    struct tm tm_local;
    if (localtime_r(&mtime, &tm_local) != NULL) {
        if (strftime(salida, 20, "%Y-%m-%d %H:%M:%S", &tm_local) > 0) {
            return;
        }
    }
    /* Respaldo seguro en caso de fechas fuera de rango representable */
    snprintf(salida, 20, "0000-00-00 00:00:00");
}

/*
 * Obtiene el destino textual de un enlace simbólico empleando readlink().
 * - Agrega explícitamente el terminador nulo '\0' (readlink no lo añade).
 * - Comprueba truncamiento: si la cantidad de bytes devuelta es igual al tamaño
 *   del búfer reservado, significa que el destino pudo truncarse, por lo que se
 *   duplica el búfer y se reintenta hasta garantizar la lectura íntegra.
 */
static char *leer_destino_enlace(const char *ruta, off_t tamano_pista) {
    size_t capacidad = 256;
    if (tamano_pista > 0 && (uintmax_t)tamano_pista < 65536U) {
        capacidad = (size_t)tamano_pista + 2;
    }

    char *buffer = NULL;
    for (;;) {
        char *nuevo = (char *)realloc(buffer, capacidad);
        if (nuevo == NULL) {
            free(buffer);
            errno = ENOMEM;
            return NULL;
        }
        buffer = nuevo;

        ssize_t leidos = readlink(ruta, buffer, capacidad);
        if (leidos < 0) {
            int err_guardado = errno;
            free(buffer);
            errno = err_guardado;
            return NULL;
        }

        /*
         * Si leidos < capacidad, hay certeza de que no hubo truncamiento y
         * además existe espacio válido para escribir el terminador '\0'.
         */
        if ((size_t)leidos < capacidad) {
            buffer[leidos] = '\0';
            return buffer;
        }

        /* Posible truncamiento (p. ej. enlaces dinámicos en /proc): crecer búfer */
        if (capacidad > (SIZE_MAX / 2)) {
            free(buffer);
            errno = ENAMETOOLONG;
            return NULL;
        }
        capacidad *= 2;
    }
}

/*
 * Evalúa si una entrada cuyos metadatos ya fueron obtenidos con lstat()
 * satisface simultáneamente todos los filtros activos (--tipo y --min-tamano).
 */
static bool cumple_filtros(char tipo, off_t tamano, const Opciones *opc) {
    if (opc->filtrar_tipo && tipo != opc->tipo_buscado) {
        return false;
    }
    if (opc->filtrar_tamano) {
        if (tamano < 0 || (uintmax_t)tamano < opc->min_tamano) {
            return false;
        }
    }
    return true;
}

/*
 * Construye un registro EntradaInfo completo y lo añade a la lista de salida.
 * Si la entrada es un enlace simbólico ('l'), consulta su destino con readlink().
 */
static bool registrar_entrada_mostrable(
    const char *ruta,
    const struct stat *st,
    char tipo,
    ListaEntradas *lista,
    bool *hubo_error
) {
    EntradaInfo info;
    memset(&info, 0, sizeof(info));

    info.tipo = tipo;
    formatear_permisos(st->st_mode, info.permisos);
    info.uid = (uintmax_t)st->st_uid;
    info.gid = (uintmax_t)st->st_gid;
    info.inodo = (uintmax_t)st->st_ino;
    info.enlaces = (uintmax_t)st->st_nlink;
    info.tamano = (intmax_t)st->st_size;
    formatear_fecha_modificacion(st->st_mtime, info.modificacion);

    info.ruta = duplicar_cadena(ruta);
    if (info.ruta == NULL) {
        fprintf(stderr, "minils: error de memoria al copiar ruta '%s': %s\n",
                ruta, strerror(ENOMEM));
        *hubo_error = true;
        return false;
    }

    if (tipo == 'l') {
        info.destino_enlace = leer_destino_enlace(ruta, st->st_size);
        if (info.destino_enlace == NULL) {
            fprintf(stderr, "minils: '%s': no se pudo leer el enlace simbólico: %s\n",
                    ruta, strerror(errno));
            free(info.ruta);
            *hubo_error = true;
            /* Continuamos con las demás entradas si el enlace desapareció o falló */
            return true;
        }
    }

    if (!agregar_entrada(lista, &info)) {
        fprintf(stderr, "minils: error de memoria al guardar '%s': %s\n",
                ruta, strerror(ENOMEM));
        liberar_entrada(&info);
        *hubo_error = true;
        return false;
    }

    return true;
}

/* ============================================================================
 * RECORRIDO DE DIRECTORIOS (opendir, readdir, closedir + lstat)
 * ============================================================================ */

/*
 * Recorre el contenido de un directorio real usando opendir/readdir/closedir.
 * - Omite únicamente las entradas especiales "." y ".." (incluye ocultos ".x").
 * - Usa lstat() para inspeccionar la propia entrada sin seguir enlaces simbólicos.
 * - Si --recursivo está activo, desciende únicamente en directorios reales
 *   (S_ISDIR sobre lstat), independientemente de si el directorio mismo fue
 *   filtrado por --tipo o --min-tamano. Nunca sigue enlaces simbólicos.
 * - Si un subdirectorio es inaccesible o un archivo desaparece en mitad del
 *   recorrido, informa ruta y causa por stderr, marca hubo_error y continúa.
 */
static bool recorrer_directorio(
    const char *ruta_dir,
    const Opciones *opc,
    ListaEntradas *lista,
    bool *hubo_error
) {
    DIR *dir = opendir(ruta_dir);
    if (dir == NULL) {
        fprintf(stderr, "minils: '%s': %s\n", ruta_dir, strerror(errno));
        *hubo_error = true;
        return true; /* Error recuperable: continuar con el resto del recorrido */
    }

    for (;;) {
        /*
         * Reiniciamos errno antes de readdir() para distinguir correctamente
         * el fin normal del directorio (NULL con errno == 0) de un fallo real
         * de lectura (NULL con errno != 0).
         */
        errno = 0;
        struct dirent *entrada = readdir(dir);
        if (entrada == NULL) {
            if (errno != 0) {
                fprintf(stderr, "minils: error leyendo directorio '%s': %s\n",
                        ruta_dir, strerror(errno));
                *hubo_error = true;
            }
            break;
        }

        /* Omitir exclusivamente "." y ".."; conservar cualquier otro oculto */
        if (strcmp(entrada->d_name, ".") == 0 || strcmp(entrada->d_name, "..") == 0) {
            continue;
        }

        char *ruta_hija = construir_ruta_hija(ruta_dir, entrada->d_name);
        if (ruta_hija == NULL) {
            fprintf(stderr, "minils: '%s/%s': error reservando memoria para ruta\n",
                    ruta_dir, entrada->d_name);
            *hubo_error = true;
            closedir(dir);
            return false;
        }

        struct stat st;
        if (lstat(ruta_hija, &st) != 0) {
            /* Ejemplo: archivo borrado durante el recorrido; informar y seguir */
            fprintf(stderr, "minils: '%s': %s\n", ruta_hija, strerror(errno));
            *hubo_error = true;
            free(ruta_hija);
            continue;
        }

        char tipo = obtener_tipo_entrada(st.st_mode);

        if (cumple_filtros(tipo, st.st_size, opc)) {
            if (!registrar_entrada_mostrable(ruta_hija, &st, tipo, lista, hubo_error)) {
                free(ruta_hija);
                closedir(dir);
                return false;
            }
        }

        /*
         * Regla clave de recursividad:
         * Descender únicamente si es un directorio real (S_ISDIR sobre lstat).
         * Los enlaces simbólicos tienen S_ISLNK, por lo que jamás se recorren
         * aunque apunten a un directorio o formen ciclos (como ln -s . ciclo).
         * Además, el descenso ocurre aunque --tipo f o --min-tamano oculten al
         * directorio padre.
         */
        if (opc->recursivo && S_ISDIR(st.st_mode)) {
            if (!recorrer_directorio(ruta_hija, opc, lista, hubo_error)) {
                free(ruta_hija);
                closedir(dir);
                return false;
            }
        }

        free(ruta_hija);
    }

    if (closedir(dir) != 0) {
        fprintf(stderr, "minils: error al cerrar directorio '%s': %s\n",
                ruta_dir, strerror(errno));
        *hubo_error = true;
    }

    return true;
}

/* ============================================================================
 * FUNCIONES DE COMPARACIÓN PARA qsort()
 * ============================================================================ */

/* Comparador para --orden nombre: orden ascendente por bytes (strcmp) */
static int comparar_por_nombre(const void *a, const void *b) {
    const EntradaInfo *ea = (const EntradaInfo *)a;
    const EntradaInfo *eb = (const EntradaInfo *)b;
    return strcmp(ea->ruta, eb->ruta);
}

/*
 * Comparador para --orden tamano:
 * 1. st_size descendente (mayor primero). Se usan comparaciones explícitas en
 *    lugar de restas para evitar desbordamiento con archivos grandes (> 2 GiB).
 * 2. En caso de empate de tamaño, ruta ascendente con strcmp().
 */
static int comparar_por_tamano(const void *a, const void *b) {
    const EntradaInfo *ea = (const EntradaInfo *)a;
    const EntradaInfo *eb = (const EntradaInfo *)b;

    if (ea->tamano > eb->tamano) {
        return -1;
    }
    if (ea->tamano < eb->tamano) {
        return 1;
    }
    return strcmp(ea->ruta, eb->ruta);
}

/* ============================================================================
 * PROCESAMIENTO Y VALIDACIÓN DE ARGUMENTOS (argc / argv)
 * ============================================================================ */

static void imprimir_ayuda(const char *nombre_prog) {
    printf(
        "Uso:\n"
        "  %s [--recursivo] [--tipo f|d|l] [--min-tamano N]\n"
        "           [--orden nombre|tamano] RUTA\n"
        "  %s --ayuda\n\n"
        "Descripción:\n"
        "  Inspecciona archivos y directorios reales de Linux consultando sus\n"
        "  metadatos con lstat() y readlink(), permitiendo recorrer, filtrar y\n"
        "  ordenar las entradas encontradas.\n\n"
        "Opciones:\n"
        "  --recursivo        Incluye descendientes de directorios reales.\n"
        "                     Nunca desciende por enlaces simbólicos.\n"
        "  --tipo f|d|l       Muestra solo el tipo indicado:\n"
        "                       f: archivo regular\n"
        "                       d: directorio\n"
        "                       l: enlace simbólico\n"
        "  --min-tamano N     Muestra entradas con st_size >= N bytes (N >= 0).\n"
        "  --orden CRITERIO   Ordena la salida por:\n"
        "                       nombre: ruta ascendente con strcmp (predeterminado)\n"
        "                       tamano: st_size descendente; empate por ruta ascendente\n"
        "  --ayuda            Muestra esta ayuda y termina con código 0.\n\n"
        "Ejemplos:\n"
        "  %s ./datos\n"
        "  %s --recursivo ./datos\n"
        "  %s --recursivo --tipo f --min-tamano 1024 ./datos\n"
        "  %s --orden tamano ./datos\n"
        "  %s --tipo l ./datos\n",
        nombre_prog, nombre_prog, nombre_prog, nombre_prog,
        nombre_prog, nombre_prog, nombre_prog
    );
}

/*
 * Parsea de forma estricta un entero no negativo usando strtoumax().
 * Rechaza cadenas vacías, signos negativos ('-'), espacios, sufijos no
 * numéricos (como "1024kb" o "12.5") y desbordamientos (ERANGE).
 */
static bool parsear_tamano_no_negativo(const char *texto, uintmax_t *destino) {
    if (texto == NULL || texto[0] == '\0') {
        return false;
    }

    /* Permitir opcionalmente un signo '+', pero rechazar '-' o espacios */
    const char *inicio_digitos = (texto[0] == '+') ? (texto + 1) : texto;
    if (inicio_digitos[0] == '\0') {
        return false;
    }

    for (const char *p = inicio_digitos; *p != '\0'; p++) {
        if (!isdigit((unsigned char)*p)) {
            return false;
        }
    }

    errno = 0;
    char *fin = NULL;
    uintmax_t valor = strtoumax(texto, &fin, 10);
    if (errno == ERANGE || fin == texto || *fin != '\0') {
        return false;
    }

    *destino = valor;
    return true;
}

static bool validar_valor_tipo(const char *valor, char *salida_tipo) {
    if (valor != NULL && valor[0] != '\0' && valor[1] == '\0') {
        if (valor[0] == 'f' || valor[0] == 'd' || valor[0] == 'l') {
            *salida_tipo = valor[0];
            return true;
        }
    }
    return false;
}

static bool validar_valor_orden(const char *valor, ModoOrden *salida_orden) {
    if (valor == NULL) {
        return false;
    }
    if (strcmp(valor, "nombre") == 0) {
        *salida_orden = ORDEN_NOMBRE;
        return true;
    }
    if (strcmp(valor, "tamano") == 0) {
        *salida_orden = ORDEN_TAMANO;
        return true;
    }
    return false;
}

/*
 * Analiza argc y argv admitiendo tanto el formato "--opcion valor" como
 * "--opcion=valor", además del separador estándar "--" para rutas que
 * comiencen con guion.
 */
static bool procesar_argumentos(int argc, char *argv[], Opciones *opc) {
    memset(opc, 0, sizeof(*opc));
    opc->orden = ORDEN_NOMBRE;

    bool fin_opciones = false;

    for (int i = 1; i < argc; i++) {
        const char *arg = argv[i];

        if (!fin_opciones && strcmp(arg, "--") == 0) {
            fin_opciones = true;
            continue;
        }

        if (!fin_opciones && arg[0] == '-' && arg[1] != '\0') {
            if (strcmp(arg, "--ayuda") == 0) {
                opc->mostrar_ayuda = true;
            } else if (strcmp(arg, "--recursivo") == 0) {
                opc->recursivo = true;
            } else if (strcmp(arg, "--tipo") == 0 || strncmp(arg, "--tipo=", 7) == 0) {
                const char *valor = NULL;
                if (arg[6] == '=') {
                    valor = arg + 7;
                } else if (i + 1 < argc) {
                    valor = argv[++i];
                } else {
                    fprintf(stderr, "minils: la opción '--tipo' requiere un argumento (f, d o l).\n");
                    return false;
                }

                if (!validar_valor_tipo(valor, &opc->tipo_buscado)) {
                    fprintf(stderr, "minils: tipo inválido '%s' (valores permitidos: f, d, l).\n", valor);
                    return false;
                }
                opc->filtrar_tipo = true;
            } else if (strcmp(arg, "--min-tamano") == 0 || strncmp(arg, "--min-tamano=", 13) == 0) {
                const char *valor = NULL;
                if (arg[12] == '=') {
                    valor = arg + 13;
                } else if (i + 1 < argc) {
                    valor = argv[++i];
                } else {
                    fprintf(stderr, "minils: la opción '--min-tamano' requiere un entero no negativo.\n");
                    return false;
                }

                if (!parsear_tamano_no_negativo(valor, &opc->min_tamano)) {
                    fprintf(stderr, "minils: tamaño mínimo inválido '%s' (debe ser un entero >= 0).\n", valor);
                    return false;
                }
                opc->filtrar_tamano = true;
            } else if (strcmp(arg, "--orden") == 0 || strncmp(arg, "--orden=", 8) == 0) {
                const char *valor = NULL;
                if (arg[7] == '=') {
                    valor = arg + 8;
                } else if (i + 1 < argc) {
                    valor = argv[++i];
                } else {
                    fprintf(stderr, "minils: la opción '--orden' requiere un criterio (nombre o tamano).\n");
                    return false;
                }

                if (!validar_valor_orden(valor, &opc->orden)) {
                    fprintf(stderr, "minils: criterio de orden inválido '%s' (use 'nombre' o 'tamano').\n", valor);
                    return false;
                }
            } else {
                fprintf(stderr, "minils: opción desconocida '%s'. Use '--ayuda' para ver el uso.\n", arg);
                return false;
            }
        } else {
            /* Argumento posicional (RUTA) */
            if (opc->ruta_inicial != NULL) {
                fprintf(stderr, "minils: argumento extra inesperado '%s' (solo se admite una RUTA).\n", arg);
                return false;
            }
            if (arg[0] == '\0') {
                fprintf(stderr, "minils: la ruta inicial no puede ser vacía.\n");
                return false;
            }
            opc->ruta_inicial = arg;
        }
    }

    if (opc->mostrar_ayuda) {
        return true;
    }

    if (opc->ruta_inicial == NULL) {
        fprintf(stderr, "minils: falta el argumento obligatorio RUTA. Use '--ayuda' para más información.\n");
        return false;
    }

    return true;
}

/* ============================================================================
 * IMPRESIÓN DE LA TABLA DE RESULTADOS Y DEL RESUMEN FINAL
 * ============================================================================ */

/* Calcula cuántos caracteres ocupa en base 10 un entero sin signo */
static int ancho_uintmax(uintmax_t valor) {
    int digitos = 1;
    while (valor >= 10) {
        valor /= 10;
        digitos++;
    }
    return digitos;
}

/* Calcula cuántos caracteres ocupa en base 10 un entero con signo */
static int ancho_intmax(intmax_t valor) {
    uintmax_t magnitud;
    int extra = 0;
    if (valor < 0) {
        extra = 1;
        magnitud = (uintmax_t)(-(valor + 1)) + 1U;
    } else {
        magnitud = (uintmax_t)valor;
    }
    return extra + ancho_uintmax(magnitud);
}

/*
 * Imprime la tabla alineando dinámicamente el ancho de las columnas numéricas
 * (UID, GID, INODO, ENLACES, BYTES) según los valores reales encontrados, y al
 * finalizar presenta el resumen estadístico de las entradas mostradas.
 */
static void imprimir_resultados_y_resumen(const ListaEntradas *lista) {
    int w_tipo = 4;    /* "TIPO" */
    int w_perm = 9;    /* "PERMISOS" (9 bits rwx) */
    int w_uid = 3;     /* "UID" */
    int w_gid = 3;     /* "GID" */
    int w_inodo = 5;   /* "INODO" */
    int w_enlaces = 7; /* "ENLACES" */
    int w_bytes = 5;   /* "BYTES" */
    int w_modif = 19;  /* "AAAA-MM-DD HH:MM:SS" */

    size_t cnt_regulares = 0;
    size_t cnt_directorios = 0;
    size_t cnt_enlaces = 0;
    size_t cnt_otros = 0;
    uintmax_t suma_bytes_regulares = 0;

    for (size_t i = 0; i < lista->cantidad; i++) {
        const EntradaInfo *e = &lista->datos[i];

        int d_uid = ancho_uintmax(e->uid);
        int d_gid = ancho_uintmax(e->gid);
        int d_ino = ancho_uintmax(e->inodo);
        int d_lnk = ancho_uintmax(e->enlaces);
        int d_byt = ancho_intmax(e->tamano);

        if (d_uid > w_uid) w_uid = d_uid;
        if (d_gid > w_gid) w_gid = d_gid;
        if (d_ino > w_inodo) w_inodo = d_ino;
        if (d_lnk > w_enlaces) w_enlaces = d_lnk;
        if (d_byt > w_bytes) w_bytes = d_byt;

        switch (e->tipo) {
            case 'f':
                cnt_regulares++;
                if (e->tamano > 0) {
                    suma_bytes_regulares += (uintmax_t)e->tamano;
                }
                break;
            case 'd':
                cnt_directorios++;
                break;
            case 'l':
                cnt_enlaces++;
                break;
            default:
                cnt_otros++;
                break;
        }
    }

    /* Encabezado de columnas idéntico al estilo del Anexo A */
    printf("%-*s %-*s %-*s %-*s %-*s %-*s %-*s %-*s %s\n",
           w_tipo, "TIPO",
           w_perm, "PERMISOS",
           w_uid, "UID",
           w_gid, "GID",
           w_inodo, "INODO",
           w_enlaces, "ENLACES",
           w_bytes, "BYTES",
           w_modif, "MODIFICACION",
           "RUTA");

    /* Filas: una entrada por línea */
    for (size_t i = 0; i < lista->cantidad; i++) {
        const EntradaInfo *e = &lista->datos[i];

        printf("%-*c %-*s %-*ju %-*ju %-*ju %-*ju %-*jd %-*s %s",
               w_tipo, e->tipo,
               w_perm, e->permisos,
               w_uid, e->uid,
               w_gid, e->gid,
               w_inodo, e->inodo,
               w_enlaces, e->enlaces,
               w_bytes, e->tamano,
               w_modif, e->modificacion,
               e->ruta);

        if (e->tipo == 'l' && e->destino_enlace != NULL) {
            printf(" -> %s", e->destino_enlace);
        }
        putchar('\n');
    }

    /*
     * Resumen final obligatorio sobre las entradas mostradas:
     * - Dos enlaces duros al mismo i-nodo cuentan como dos entradas y suman
     *   ambos st_size (no representa espacio físico ocupado en bloques).
     */
    printf("\nResumen:\n");
    printf("Entradas mostradas: %zu\n", lista->cantidad);
    printf("Archivos regulares: %zu\n", cnt_regulares);
    printf("Directorios:        %zu\n", cnt_directorios);
    printf("Enlaces simbolicos: %zu\n", cnt_enlaces);
    printf("Otros:              %zu\n", cnt_otros);
    printf("Bytes de archivos regulares: %ju\n", suma_bytes_regulares);
}

/* ============================================================================
 * PUNTO DE ENTRADA PRINCIPAL
 * ============================================================================ */

int main(int argc, char *argv[]) {
    Opciones opc;
    if (!procesar_argumentos(argc, argv, &opc)) {
        return EXIT_FAILURE;
    }

    if (opc.mostrar_ayuda) {
        imprimir_ayuda(argv[0]);
        return EXIT_SUCCESS;
    }

    /*
     * Inspeccionamos la ruta inicial con lstat() (sin seguir enlaces simbólicos):
     * - Si no existe o no se puede consultar, informamos por stderr y salimos != 0.
     * - Si es un directorio real, listamos sus entradas sin incluir el propio
     *   directorio inicial.
     * - Si es un archivo regular, un enlace simbólico (incluso si apunta a un
     *   directorio o está roto) u otro objeto, evaluamos esa única entrada.
     */
    struct stat st_inicial;
    if (lstat(opc.ruta_inicial, &st_inicial) != 0) {
        fprintf(stderr, "minils: '%s': %s\n", opc.ruta_inicial, strerror(errno));
        return EXIT_FAILURE;
    }

    ListaEntradas lista;
    inicializar_lista(&lista);
    bool hubo_error = false;

    if (S_ISDIR(st_inicial.st_mode)) {
        if (!recorrer_directorio(opc.ruta_inicial, &opc, &lista, &hubo_error)) {
            liberar_lista(&lista);
            return EXIT_FAILURE;
        }
    } else {
        char tipo_inicial = obtener_tipo_entrada(st_inicial.st_mode);
        if (cumple_filtros(tipo_inicial, st_inicial.st_size, &opc)) {
            if (!registrar_entrada_mostrable(
                    opc.ruta_inicial, &st_inicial, tipo_inicial, &lista, &hubo_error)) {
                liberar_lista(&lista);
                return EXIT_FAILURE;
            }
        }
    }

    /* Ordenamos la totalidad de las entradas mostradas según --orden */
    if (lista.cantidad > 1) {
        if (opc.orden == ORDEN_TAMANO) {
            qsort(lista.datos, lista.cantidad, sizeof(EntradaInfo), comparar_por_tamano);
        } else {
            qsort(lista.datos, lista.cantidad, sizeof(EntradaInfo), comparar_por_nombre);
        }
    }

    imprimir_resultados_y_resumen(&lista);
    liberar_lista(&lista);

    return hubo_error ? EXIT_FAILURE : EXIT_SUCCESS;
}
