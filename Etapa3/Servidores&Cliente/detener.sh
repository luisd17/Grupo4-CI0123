#!/bin/bash
#apaga lo de ./iniciar.sh, los servidores reciben ctrl+c para mandar el 72

cd "$(dirname "$0")"
if [ ! -f .pids ]; then
    echo "no hay nada corriendo (no existe .pids)"
    exit 0
fi

PIDS=($(cat .pids))
#primero los servidores, para que el intermediario reciba el 72
for pid in "${PIDS[@]:1}"; do kill -INT "$pid" 2>/dev/null; done
sleep 1
kill "${PIDS[0]}" 2>/dev/null
rm -f .pids
echo "apagados; los eventos quedaron en bitacora-*.log"
