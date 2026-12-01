Práctica 2: Comunicación Cliente-Servidor con Sockets TCP e Hilos en Linux

1. Dataset y lectura desde disco

Para las pruebas se utiliza datos.csv, un archivo separado por comas con 5 columnas: id,producto,categoria,precio,ciudad.

El repositorio incluye un archivo base pequeño para pruebas rápidas y el script generar_dataset.sh (ejecutable con make dataset), que genera 100.000 registros (~5.0 MB) para verificar el comportamiento del programa con archivos grandes.

En lugar de subir el archivo completo a memoria RAM, cada hilo del servidor abre su propio descriptor de lectura (fopen) y recorre el archivo línea por línea usando fgets() con un buffer de 4096 bytes. De esta manera el consumo de memoria del proceso se mantiene bajo y constante sin importar cuántas filas tenga el CSV.

2. Compilación y ejecución

Compilar el proyecto y generar el dataset grande:

make
make dataset


Arrancar el servidor (Computador 2):

./servidor 8080


Arrancar el cliente (Computador 1):
Se debe pasar la IP (o hostname) del servidor y el puerto:

./cliente 192.168.1.45 8080


3. Protocolo de comunicación

Como TCP maneja un flujo continuo de bytes y no paquetes separados, definimos un protocolo de texto delimitado por saltos de línea (\n). Para no hacer llamadas recv() de un solo byte, tanto cliente como servidor usan una estructura de lectura con buffer interno (conn_t) que lee bloques de hasta 4096 bytes y extrae línea por línea.

Comandos que envía el cliente:

BUSCAR_COL1:<texto>\n -> Busca coincidencias en la columna producto.

BUSCAR_COL2:<texto>\n -> Busca coincidencias en la columna categoria.

SALIR\n -> Avisa al servidor que el cliente va a cerrar la sesión.

Respuestas que devuelve el servidor:

Envía cada línea del CSV que coincida con la búsqueda terminada en \n.

Si no encuentra nada, envía SIN_RESULTADOS\n.

Al terminar cualquier consulta, siempre envía FIN_RESPUESTA\n para que el cliente sepa que ya puede volver a mostrar el menú.

4. Concurrencia y manejo de desconexiones

Hilos POSIX: El hilo principal crea el socket de escucha (socket, bind, listen) y queda bloqueado en accept(). Cada vez que entra un cliente, reserva memoria para sus datos (client_info_t), crea un hilo con pthread_create() y lo desvincula con pthread_detach() para que el sistema libere sus recursos al terminar.

Evitar condiciones de carrera: No usamos variables globales compartidas. Cada hilo trabaja sobre su propia pila, abre su propio FILE* en modo lectura y usa strtok_r() (versión segura para hilos) para partir las columnas.

Desconexiones:

Normal: El cliente elige la opción de salir, envía SALIR\n, el hilo cierra el socket (close) y termina.

Remota: Si el cliente cierra el terminal, recv() retorna 0 (EOF). El hilo detecta el cierre y libera el descriptor.

Abrupta: Se ignora la señal SIGPIPE en el main para evitar que el servidor completo se caiga si intenta responderle a un cliente que perdió conexión de golpe.

5. Observaciones con herramientas de Linux

Durante la ejecución de prueba con el servidor y dos clientes conectados simultáneamente, se inspeccionó el estado del sistema operativo:

Hilos activos (ps -eLf | grep servidor):
Se verificó que el proceso principal del servidor (PID: 4186) gestiona múltiples hilos ligeros bajo el mismo espacio de memoria:

LWP 4186: Hilo principal encargado de recibir conexiones en accept().

LWP 4658: Hilo trabajador atendiendo al primer cliente conectado.

LWP 5039: Hilo trabajador atendiendo al segundo cliente conectado.

Descriptores de archivo y sockets (lsof -p 4186 y ss -tp):
Se observaron los descriptores abiertos por el proceso servidor:

FD 0, 1, 2: Entrada, salida y error estándar (/dev/pts/1).

FD 3: Socket TCP pasivo en estado LISTEN esperando peticiones en el puerto 8080.

FD 4 y FD 5: Sockets TCP activos en estado ESTABLISHED conectados a los puertos efímeros 59668 y 35846 de los dos clientes respectivamente.

6. Uso de herramientas de IA

Se usó inteligencia artificial como apoyo para revisar el manejo del buffer de lectura sobre TCP (conn_t), verificar el uso de funciones reentrantes con pthreads y estructurar el script de generación de datos de prueba.