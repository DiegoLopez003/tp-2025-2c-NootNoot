#!/bin/bash

# ================= CONFIGURACIÓN =================
# Rutas de los Binarios
BIN_MASTER="./master/bin/master"
BIN_STORAGE="./storage/bin/storage"
BIN_WORKER="./worker/bin/worker"
BIN_QUERY="./query_control/bin/query_control"

# Rutas REALES de los archivos .config (Para editar con sed)
FILE_CFG_MASTER="master/ejemplo_master.config"
FILE_CFG_STORAGE="storage/ejemplo_storage.config"
FILE_CFG_QUERY="query_control/ejemplo_query.config"
FILE_CFG_WORKER="worker/worker.config"

# Nombres CORTOS para los argumentos (Lo que espera tu código C)
ARG_MASTER="ejemplo_master"
ARG_STORAGE="ejemplo_storage"
ARG_QUERY="ejemplo_query"
# El Worker SÍ recibe la ruta relativa, según tu main_worker.c
ARG_WORKER="worker/worker.config"

# Ruta de los scripts de prueba
PATH_QUERIES="/home/utnso/queries"

# Función para matar procesos viejos
cleanup() {
    echo "🧹 Limpiando procesos anteriores..."
    killall -q master storage worker query_control
    sleep 2
}

# Función para modificar config
set_config() {
    key=$1
    value=$2
    file=$3
    sed -i "s|^$key=.*|$key=$value|" "$file"
}

# ================= INICIO =================
cleanup
echo "🚀 INICIANDO PRUEBAS OFICIALES - MASTER OF FILES"
echo "================================================"

# ---------------------------------------------------------
# PRUEBA 1: PLANIFICACIÓN FIFO
# ---------------------------------------------------------
echo "🔹 [PRUEBA 1] Planificación FIFO"
set_config "ALGORITMO_PLANIFICACION" "FIFO" "$FILE_CFG_MASTER"
set_config "FRESH_START" "TRUE" "$FILE_CFG_STORAGE"

# Levantar entorno (Usando nombres cortos para Master/Storage)
$BIN_STORAGE "$ARG_STORAGE" > /dev/null 2>&1 &
sleep 2
$BIN_MASTER "$ARG_MASTER" > /dev/null 2>&1 &
sleep 2
$BIN_WORKER "$ARG_WORKER" 1 > /dev/null 2>&1 &
sleep 2

echo "   🧪 Ejecutando FIFO_1..."
# Query Control también usa nombre corto
$BIN_QUERY "$ARG_QUERY" "FIFO_1" 1 

echo "   ✅ Fin Prueba FIFO."
cleanup

# ---------------------------------------------------------
# PRUEBA 2: PLANIFICACIÓN PRIORIDADES (AGING)
# ---------------------------------------------------------
echo "🔹 [PRUEBA 2] Planificación PRIORIDADES"
set_config "ALGORITMO_PLANIFICACION" "PRIORIDADES" "$FILE_CFG_MASTER"
set_config "TIEMPO_AGING" "1000" "$FILE_CFG_MASTER"
set_config "FRESH_START" "FALSE" "$FILE_CFG_STORAGE"

$BIN_STORAGE "$ARG_STORAGE" > /dev/null 2>&1 &
sleep 2
$BIN_MASTER "$ARG_MASTER" > /dev/null 2>&1 &
sleep 2
$BIN_WORKER "$ARG_WORKER" 1 > /dev/null 2>&1 &
sleep 2

echo "   🧪 Ejecutando AGING_1..."
$BIN_QUERY "$ARG_QUERY" "AGING_1" 1

echo "   ✅ Fin Prueba Prioridades."
cleanup

# ---------------------------------------------------------
# PRUEBA 3: MEMORIA (LRU)
# ---------------------------------------------------------
echo "🔹 [PRUEBA 3] Memoria LRU"
set_config "ALGORITMO_REEMPLAZO" "LRU" "$FILE_CFG_WORKER"
set_config "TAM_MEMORIA" "128" "$FILE_CFG_WORKER" 
set_config "FRESH_START" "TRUE" "$FILE_CFG_STORAGE"

$BIN_STORAGE "$ARG_STORAGE" > /dev/null 2>&1 &
sleep 2
$BIN_MASTER "$ARG_MASTER" > /dev/null 2>&1 &
sleep 2
$BIN_WORKER "$ARG_WORKER" 1 > /dev/null 2>&1 &
sleep 2

echo "   🧪 Ejecutando MEMORIA_WORKER..."
$BIN_QUERY "$ARG_QUERY" "MEMORIA_WORKER" 1

echo "   ✅ Fin Prueba Memoria LRU."
cleanup

# ---------------------------------------------------------
# PRUEBA 4: FILE SYSTEM (STORAGE)
# ---------------------------------------------------------
echo "🔹 [PRUEBA 4] File System (Storage)"
set_config "FRESH_START" "TRUE" "$FILE_CFG_STORAGE"

$BIN_STORAGE "$ARG_STORAGE" > /dev/null 2>&1 &
sleep 2
$BIN_MASTER "$ARG_MASTER" > /dev/null 2>&1 &
sleep 2
$BIN_WORKER "$ARG_WORKER" 1 > /dev/null 2>&1 &
sleep 2

echo "   🧪 Ejecutando STORAGE_1..."
$BIN_QUERY "$ARG_QUERY" "STORAGE_1" 1

echo "   ✅ Fin Prueba Storage 1."
cleanup

# ---------------------------------------------------------
# PRUEBA 5: ERRORES
# ---------------------------------------------------------
echo "🔹 [PRUEBA 5] Manejo de Errores"
set_config "FRESH_START" "TRUE" "$FILE_CFG_STORAGE"

$BIN_STORAGE "$ARG_STORAGE" > /dev/null 2>&1 &
sleep 2
$BIN_MASTER "$ARG_MASTER" > /dev/null 2>&1 &
sleep 2
$BIN_WORKER "$ARG_WORKER" 1 > /dev/null 2>&1 &
sleep 2

echo "   🧪 Ejecutando LECTURA_FUERA_DEL_LIMITE..."
$BIN_QUERY "$ARG_QUERY" "LECTURA_FUERA_DEL_LIMITE" 1

echo "   ✅ Fin Prueba Errores."
cleanup

echo "====================================================="
echo "🏁 TODAS LAS PRUEBAS FINALIZADAS 🏁"