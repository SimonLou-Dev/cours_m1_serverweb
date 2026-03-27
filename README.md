# progsyslinux

Exemples de serveurs réseau en C sous Linux : gestion de la concurrence par fork, threads POSIX, et epoll + pool de threads.

## Programmes

### `webserver` — Serveur HTTP (port 8080)

Serveur HTTP statique avec un thread acceptor (epoll) et un pool de 4 workers.

- Sert les fichiers depuis `./www/`
- Détection MIME basique (`.html`, `.css`, `.png`, `.json`)
- Protection path traversal via `realpath`

### `echoservfork` — Echo server (port 9000)

Chaque connexion cliente est gérée dans un processus fils créé par `fork()`.
`SIGCHLD` est ignoré pour éviter les zombies.

### `echoservthread` — Echo server (port 9000)

Chaque connexion cliente est gérée dans un thread POSIX détaché (`pthread_detach`).

## Compilation

```sh
make           # compile les 3 programmes
make clean     # supprime les binaires
```

## Exécution

```sh
make run-web     # lance le serveur HTTP  (port 8080)
make run-fork    # lance l'echo server fork    (port 9000)
make run-thread  # lance l'echo server thread  (port 9000)
```

## Dépendances

- `gcc`
- `make`
- `pthreads` (libpthread)
- Linux (epoll, sendfile)
