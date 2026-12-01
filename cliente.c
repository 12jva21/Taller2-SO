#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <pthread.h>
#include <signal.h>

#define BUFFER_SIZE 4096
#define CSV_FILE "datos.csv"

// Estructura de lectura con buffer interno para evitar llamadas recv() de 1 byte
typedef struct {
    int fd;
    char buf[BUFFER_SIZE];
    size_t start;
    size_t end;
} conn_t;

// Estructura para pasar datos al hilo trabajador
typedef struct {
    int client_fd;
    struct sockaddr_in client_addr;
} client_info_t;

void conn_init(conn_t *c, int fd) {
    c->fd = fd;
    c->start = 0;
    c->end = 0;
}

// Envía todos los bytes asegurando que no queden envíos parciales en TCP
int send_all(int sockfd, const char *buf, size_t len) {
    size_t total = 0;
    while (total < len) {
        ssize_t n = send(sockfd, buf + total, len - total, 0);
        if (n <= 0) return -1;
        total += n;
    }
    return 0;
}

// Lee bloques grandes de TCP (limpio en strace) y extrae una línea completa hasta '\n'
ssize_t recv_line(conn_t *c, char *out, size_t max_len) {
    size_t out_idx = 0;
    while (out_idx < max_len - 1) {
        if (c->start == c->end) {
            ssize_t n = recv(c->fd, c->buf, sizeof(c->buf), 0);
            if (n == 0) return (out_idx > 0) ? (ssize_t)out_idx : 0; // Desconexión remota
            if (n < 0) return -1; // Error o desconexión abrupta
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

// Búsqueda secuencial en disco sin cargar el archivo completo en RAM
void buscar_en_csv(int client_fd, int columna_objetivo, const char *criterio) {
    FILE *fp = fopen(CSV_FILE, "r");
    if (!fp) {
        perror("Error abriendo el CSV");
        send_all(client_fd, "ERROR_SERVIDOR\nFIN_RESPUESTA\n", 29);
        return;
    }

    char linea[BUFFER_SIZE];
    char linea_copia[BUFFER_SIZE];
    int encontrados = 0;

    // Descartar encabezado del CSV
    if (fgets(linea, sizeof(linea), fp) == NULL) {
        fclose(fp);
        send_all(client_fd, "SIN_RESULTADOS\nFIN_RESPUESTA\n", 29);
        return;
    }

    while (fgets(linea, sizeof(linea), fp) != NULL) {
        strncpy(linea_copia, linea, sizeof(linea_copia));
        linea_copia[sizeof(linea_copia) - 1] = '\0';
        linea_copia[strcspn(linea_copia, "\r\n")] = 0;

        char *token;
        char *rest = linea_copia;
        int col_actual = 0;
        int coincide = 0;

        while ((token = strtok_r(rest, ",", &rest)) != NULL) {
            if (col_actual == columna_objetivo) {
                if (strstr(token, criterio) != NULL) {
                    coincide = 1;
                }
                break;
            }
            col_actual++;
        }

        if (coincide) {
            encontrados++;
            if (send_all(client_fd, linea, strlen(linea)) < 0) break;
            if (linea[strlen(linea) - 1] != '\n') {
                if (send_all(client_fd, "\n", 1) < 0) break;
            }
        }
    }

    fclose(fp);

    if (encontrados == 0) {
        send_all(client_fd, "SIN_RESULTADOS\n", 15);
    }
    send_all(client_fd, "FIN_RESPUESTA\n", 14);
}

// Hilo de atención independiente por cliente
void *atender_cliente(void *arg) {
    client_info_t *info = (client_info_t *)arg;
    int client_fd = info->client_fd;
    char ip_str[INET_ADDRSTRLEN];
    inet_ntop(AF_INET, &(info->client_addr.sin_addr), ip_str, INET_ADDRSTRLEN);
    int puerto_cli = ntohs(info->client_addr.sin_port);

    free(info); // Liberación de memoria dinámica

    conn_t conn;
    conn_init(&conn, client_fd);

    printf("[Hilo %lu] Cliente conectado desde %s:%d (FD: %d)\n",
           pthread_self(), ip_str, puerto_cli, client_fd);

    char buffer[BUFFER_SIZE];

    while (1) {
        ssize_t bytes = recv_line(&conn, buffer, sizeof(buffer));

        if (bytes == 0) {
            printf("[Hilo %lu] Cliente %s:%d cerró la conexión (EOF).\n",
                   pthread_self(), ip_str, puerto_cli);
            break;
        } else if (bytes < 0) {
            perror("[Error] Desconexión inesperada o fallo en recv");
            break;
        }

        printf("[Hilo %lu] Solicitud de %s:%d -> '%s'\n",
               pthread_self(), ip_str, puerto_cli, buffer);

        if (strcmp(buffer, "SALIR") == 0) {
            printf("[Hilo %lu] Cliente %s:%d solicitó desconexión controlada.\n",
                   pthread_self(), ip_str, puerto_cli);
            break;
        } else if (strncmp(buffer, "BUSCAR_COL1:", 12) == 0) {
            buscar_en_csv(client_fd, 1, buffer + 12);
        } else if (strncmp(buffer, "BUSCAR_COL2:", 12) == 0) {
            buscar_en_csv(client_fd, 2, buffer + 12);
        } else {
            send_all(client_fd, "COMANDO_INVALIDO\nFIN_RESPUESTA\n", 31);
        }
    }

    close(client_fd);
    printf("[Hilo %lu] Socket cerrado y recursos liberados.\n", pthread_self());
    return NULL;
}

int main(int argc, char *argv[]) {
    if (argc != 2) {
        fprintf(stderr, "Uso: %s <puerto>\n", argv[0]);
        exit(EXIT_FAILURE);
    }

    signal(SIGPIPE, SIG_IGN);

    int puerto = atoi(argv[1]);
    int server_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (server_fd < 0) {
        perror("Error al crear socket");
        exit(EXIT_FAILURE);
    }

    int opt = 1;
    if (setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt)) < 0) {
        perror("Error en setsockopt");
        close(server_fd);
        exit(EXIT_FAILURE);
    }

    struct sockaddr_in server_addr;
    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    server_addr.sin_addr.s_addr = INADDR_ANY;
    server_addr.sin_port = htons(puerto);

    if (bind(server_fd, (struct sockaddr *)&server_addr, sizeof(server_addr)) < 0) {
        perror("Error en bind");
        close(server_fd);
        exit(EXIT_FAILURE);
    }

    if (listen(server_fd, 10) < 0) {
        perror("Error en listen");
        close(server_fd);
        exit(EXIT_FAILURE);
    }

    printf("Servidor escuchando en el puerto %d (PID: %d)...\n", puerto, getpid());

    while (1) {
        client_info_t *info = malloc(sizeof(client_info_t));
        if (!info) {
            perror("Error asignando memoria");
            continue;
        }

        socklen_t addr_len = sizeof(info->client_addr);
        info->client_fd = accept(server_fd, (struct sockaddr *)&info->client_addr, &addr_len);

        if (info->client_fd < 0) {
            perror("Error en accept");
            free(info);
            continue;
        }

        pthread_t tid;
        if (pthread_create(&tid, NULL, atender_cliente, info) != 0) {
            perror("Error creando hilo");
            close(info->client_fd);
            free(info);
            continue;
        }

        pthread_detach(tid);
    }

    close(server_fd);
    return 0;
}