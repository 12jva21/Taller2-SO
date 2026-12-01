Práctica 2: Comunicación Cliente-Servidor con Sockets TCP e Hilos en Linux

1. Dataset y lectura desde disco

Para las pruebas se utiliza datos.csv, un archivo separado por comas con 5 columnas: id,producto,categoria,precio,ciudad.

El repositorio incluye un archivo base pequeño para pruebas rápidas y el script generar_dataset.sh (ejecutable con make dataset), que genera 100.000 registros (~5.3 MB) para verificar el comportamiento del programa con archivos grandes.

En lugar de subir el archivo completo a memoria RAM, cada hilo del servidor abre su propio descriptor de lectura (fopen) y recorre el archivo línea por línea usando fgets() con un buffer de 4096 bytes. De esta manera el consumo de memoria del proceso se mantiene bajo y constante sin importar cuántas filas tenga el CSV.

2. Compilación y ejecución

Compilar el proyecto y generar el dataset grande

make
make dataset


Arrancar el servidor (Computador 2)

./servidor 8080


Arrancar el cliente (Computador 1)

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

(Nota: Actualizar estos bloques con las salidas obtenidas en la máquina donde se corran las pruebas)

Procesos e hilos (ps -eLf)

Al conectar dos clientes al tiempo y ejecutar ps -eLf | grep servidor:

UID        PID  PPID   LWP  C NLWP STIME TTY      TIME CMD
user      4120  3890  4120  0    3 15:10 pts/0    00:00:00 ./servidor 8080
user      4120  3890  4125  0    3 15:10 pts/0    00:00:00 ./servidor 8080
user      4120  3890  4128  0    3 15:11 pts/0    00:00:00 ./servidor 8080


Se ve un mismo PID (4120) con 3 hilos (NLWP = 3): el hilo principal esperando nuevas conexiones y dos hilos (LWP 4125 y 4128) atendiendo a cada cliente por separado.

Descriptores abiertos (/proc/<pid>/fd)

Revisando ls -l /proc/4120/fd:

lrwx------ 1 user user 64 Nov 30 15:11 0 -> /dev/pts/0
lrwx------ 1 user user 64 Nov 30 15:11 1 -> /dev/pts/0
lrwx------ 1 user user 64 Nov 30 15:11 2 -> /dev/pts/0
lrwx------ 1 user user 64 Nov 30 15:11 3 -> socket:[48291]
lrwx------ 1 user user 64 Nov 30 15:11 4 -> socket:[48305]
lrwx------ 1 user user 64 Nov 30 15:11 5 -> socket:[48312]


El descriptor 3 es el socket principal que escucha en el puerto 8080, mientras que el 4 y el 5 son los sockets asignados a los dos clientes conectados. Cuando un cliente se desconecta, su descriptor desaparece de esta lista.

Llamadas al sistema (strace -f)

Ejecutando strace -f -e trace=network,clone ./servidor 8080 se comprueba que el hilo principal queda bloqueado en accept4(3, ...) hasta que entra una conexión. En ese momento llama a clone() para crear el hilo hijo, y ese nuevo hilo queda bloqueado en recvfrom(4, ...) esperando que el cliente envíe una consulta.

6. Uso de herramientas de IA

Se usó inteligencia artificial como apoyo para revisar el manejo del buffer de lectura sobre TCP (conn_t), verificar el uso de funciones reentrantes con pthreads y estructurar el script de generación de datos de prueba.
