# Cosas importantes para solucionar
1. revisar crear_contenido_directorio_nuevo respuecto a como se manejan los archivos. posible leak de memoria.
2. implementar los codigos de operacion
    agregado de un prototipo de funcion escritura (solo lo agrege, david, 90/11/2025)
3. implementar commons hash md5 
    la estoy haciendo, david, 90/11/2025  
4. recibir_paquete_id tiene un error errno = 4. Preguntarle a Diego que onda. Tiene que ver con que no se estya recibiendo bien el paquete del worker para establecer la conexion.

# Cosas por hacer despues
1. Validar que cuando freshStart es TRUE, si no existe el punto de montaje, terminar el programa (Ahora al novalidar tira segmentation fault)
Posibilidades
FRESSTART = TRUE implica formatear el punto de montaje
- Exista y sea un directorio. caso feliz
- Exista y que no sea un directorio (utnso/)
- Existe, es directorio, pero no tenemos los permisos suficientes (lectura/escrito)
- No exista (no esta creado el directorio)

FRESSTART = FALSE implica que no debemos borrar nada

2. Implementar logica de validacion de punto de montaje
el punto de montaje va a ser valido si
- es un directorio
- tenemos los permisos para acceder
- Dentro del path existan los directorios basicos y solo esos.

3. Implementacion de la funcion mmap (la estoy haciendo, david, 30/10/2025)
- creacion de la funcion mmap() (la estoy haciendo, david, 30/10/2025)
- creacion de la funcion msync() (la estoy haciendo, david, 30/10/2025)