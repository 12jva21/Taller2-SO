#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <netdb.h>

#define BUFFER_SIZE 4096

/* 1. CAPA DE TRANSPORTE (MISMA LÓGICA DE FLUJO TCP QUE EL SERVIDOR):
 * conn_t, send_all y recv_line garantizan envío íntegro y lectura delimitada por '\n'. */
typedef struct {
    int fd;
    char buf[BUFFER_SIZE];
    size_t start;
    size_t end;
} conn_t;

void conn_init(conn_t *c, int fd) {
    c->fd = fd;
    c->start = 0;
    c->end = 0;
}

int send_all(int sockfd, const char *buf, size_t len) {
    size_t total = 0;
    while (total < len) {
        ssize_t n = send(sockfd, buf + total, len - total, 0);
        if (n <= 0) return -1;
        total += n;
    }
    return 0;
}

ssize_t recv_line(conn_t *c, char *out, size_t max_len) {
    size_t out_idx = 0;
    while (out_idx < max_len - 1) {
        if (c->start == c->end) {
            ssize_t n = recv(c->fd, c->buf, sizeof(c->buf), 0);
            if (n == 0) return (out_idx > 0) ? (ssize_t)out_idx : 0;
            if (n < 0) return -1;
            c->start = 0;
            c->end = (size_t)n;
        }
        char ch = c->buf[c->start++];
        if (ch == '\n') break;
        if (ch != '\r') out[out_idx++] = ch;
    }
    out[out_idx] = '\0';
    return (ssize_t)out_idx;
}

int main(int argc, char *argv[]) {
    if (argc != 3) {
        fprintf(stderr, "Uso: %s <IP_o_Hostname_Servidor> <Puerto>\n", argv[0]);
        exit(EXIT_FAILURE);
    }

    const char *host = argv[1];
    const char *puerto = argv[2];

    /* 2. RESOLUCIÓN DE DIRECCIÓN Y CONEXIÓN TCP:
     * getaddrinfo() traduce IP o dominio; socket() + connect() ejecutan el 3-way handshake. */
    struct addrinfo hints, *res, *p;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;

    if (getaddrinfo(host, puerto, &hints, &res) != 0) {
        perror("Error resolviendo dirección del servidor");
        exit(EXIT_FAILURE);
    }

    int sockfd = -1;
    for (p = res; p != NULL; p = p->ai_next) {
        sockfd = socket(p->ai_family, p->ai_socktype, p->ai_protocol);
        if (sockfd < 0) continue;

        if (connect(sockfd, p->ai_addr, p->ai_addrlen) == 0) break;
        close(sockfd);
        sockfd = -1;
    }
    freeaddrinfo(res);

    if (sockfd < 0) {
        fprintf(stderr, "No se pudo conectar al servidor %s:%s\n", host, puerto);
        exit(EXIT_FAILURE);
    }

    conn_t conn;
    conn_init(&conn, sockfd);
    printf("Conectado exitosamente a %s:%s\n", host, puerto);

    int opcion = 0;
    char criterio[256];
    char mensaje[BUFFER_SIZE];
    char respuesta[BUFFER_SIZE];

    /* 3. BUCLE INTERACTIVO DE CONSULTAS (SESIÓN PERSISTENTE):
     * Permite enviar múltiples consultas sobre el mismo socket TCP hasta elegir Salir. */
    while (1) {
        printf("\n--- MENÚ DE CONSULTAS ---\n");
        printf("1. Buscar por Producto/Nombre (Columna 1)\n");
        printf("2. Buscar por Categoría (Columna 2)\n");
        printf("3. Salir\n");
        printf("Seleccione una opción: ");

        if (scanf("%d", &opcion) != 1) {
            while (getchar() != '\n');
            printf("Entrada inválida.\n");
            continue;
        }
        while (getchar() != '\n');

        if (opcion == 3) {
            send_all(sockfd, "SALIR\n", 6);
            printf("Desconectando del servidor...\n");
            break;
        } else if (opcion == 1 || opcion == 2) {
            printf("Ingrese el criterio de búsqueda: ");
            if (fgets(criterio, sizeof(criterio), stdin) == NULL) break;
            criterio[strcspn(criterio, "\r\n")] = 0;

            if (opcion == 1) {
                snprintf(mensaje, sizeof(mensaje), "BUSCAR_COL1:%s\n", criterio);
            } else {
                snprintf(mensaje, sizeof(mensaje), "BUSCAR_COL2:%s\n", criterio);
            }

            if (send_all(sockfd, mensaje, strlen(mensaje)) < 0) {
                perror("Error enviando consulta al servidor");
                break;
            }

            /* 4. RECEPCIÓN DE RESULTADOS HASTA MARCA DE FIN:
             * Lee líneas del servidor hasta recibir la palabra clave 'FIN_RESPUESTA'. */
            printf("\n--- RESULTADOS ---\n");
            int contador = 0;
            while (1) {
                ssize_t n = recv_line(&conn, respuesta, sizeof(respuesta));
                if (n <= 0) {
                    printf("\n[Error] El servidor cerró la conexión inesperadamente.\n");
                    close(sockfd);
                    exit(EXIT_FAILURE);
                }
                if (strcmp(respuesta, "FIN_RESPUESTA") == 0) break;
                if (strcmp(respuesta, "SIN_RESULTADOS") == 0) {
                    printf("No se encontraron registros que coincidan con '%s'.\n", criterio);
                } else {
                    contador++;
                    printf(" -> %s\n", respuesta);
                }
            }
            if (contador > 0) printf("Total de registros encontrados: %d\n", contador);
        } else {
            printf("Opción no válida.\n");
        }
    }

    close(sockfd);
    return 0;
}