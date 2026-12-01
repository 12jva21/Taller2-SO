#!/bin/bash
echo "Generando datos.csv con 100,000 registros..."
awk 'BEGIN {
    print "id,producto,categoria,precio,ciudad";
    productos[0]="Laptop Lenovo"; categorias[0]="Tecnologia"; ciudades[0]="Bogota";
    productos[1]="Mouse Logitech"; categorias[1]="Accesorios"; ciudades[1]="Medellin";
    productos[2]="Monitor Samsung"; categorias[2]="Tecnologia"; ciudades[2]="Cali";
    productos[3]="Teclado Mecanico"; categorias[3]="Accesorios"; ciudades[3]="Barranquilla";
    productos[4]="Audifonos Sony"; categorias[4]="Audio"; ciudades[4]="Bogota";
    productos[5]="Silla Ergonomica"; categorias[5]="Oficina"; ciudades[5]="Bucaramanga";
    for (i = 1; i <= 100000; i++) {
        idx = i % 6;
        precio = 100 + (i % 3500);
        printf "%d,%s #%d,%s,%d,%s\n", i, productos[idx], i, categorias[idx], precio, ciudades[idx];
    }
}' > datos.csv
echo "Listo: $(wc -l < datos.csv) líneas generadas ($(du -h datos.csv | cut -f1))."