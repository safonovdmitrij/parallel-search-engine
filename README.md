# Parallel Search Engine

A C++20 document search engine with parallel indexing, a custom thread-safe inverted index, and local query expansion powered by Ollama.

Search documents from the **web interface**, **CLI**, or **REST API**. Rebuild the index while searches continue using the current index.

![Web interface](docs/screenshots/web-interface.jpg)

## Features

- **Custom hash table:** separate chaining with a custom linked list, automatic resizing, and per-bucket reader/writer locks.
- **Parallel indexing:** a custom thread pool processes documents and moves their term positions into the shared index.
- **Keyword search:** documents match any query term and are ranked by the number of distinct matched terms.
- **Query expansion:** a local Ollama model adds related terms; the web interface displays progress over WebSocket.
- **Concurrent rebuilds and searches:** a new index is built separately, then replaces the current state under a lock.
- **Tests and benchmarks:** functional and thread-safety checks, indexing speedup measurements, and search load tests.

## Quick Start

**Requirements:** Docker with Docker Compose v2, an available port `8080`, and internet access for the initial build and model download. On Windows, use Docker Desktop with WSL 2.

```sh
git clone https://github.com/safonovdmitrij/parallel-search-engine.git
cd parallel-search-engine
docker compose up -d --build
docker compose logs -f server
```

The demo configuration uses the five documents in `data/functional/`. Compose starts the server and Ollama and downloads `gemma3:1b`. The first launch may take several minutes.

Wait for `Index built.` and HTTP server startup, then open **[http://127.0.0.1:8080](http://127.0.0.1:8080)**. Press `Ctrl+C` to stop following logs without stopping the containers.

Try `cat dog` or `computer`, choose a search mode, and click **Search**. Use **Index management** to rebuild with a chosen worker count from 1 to 128.

To check readiness in PowerShell:

```powershell
Invoke-RestMethod http://127.0.0.1:8080/api/health
Invoke-RestMethod http://127.0.0.1:8080/api/stats
```

Stop the system with `docker compose down`. The downloaded model is retained. After code or interface changes, run `docker compose up -d --build` again.

## Web Interface

Query expansion displays the additional terms, search stages, and ranked results:

![Query expansion results](docs/screenshots/query-expansion.jpg)

[View all screenshots](docs/screenshots/)

## Architecture

Workers load `.txt` documents, normalize tokens, collect local term positions, and add postings to the shared inverted index. Each posting stores a document ID and token positions. Different hash-table buckets can be updated concurrently.

The index stays in memory and is built on server startup. Rebuilds prepare a separate index while searches use the previous completed state. Search results include filenames and the beginning of each document as a snippet.

![Deployment architecture](diagrams/deployment.png)

[Hash table](diagrams/hash-table.drawio.png) · [Thread pool](diagrams/thread-pool.drawio.png) · [All diagrams](diagrams/)

## Use Your Own Documents

Put English `.txt` files in a directory. Subdirectories are scanned recursively; extract compressed datasets first.

Create `.env` in the repository root:

```dotenv
DATASET_DIR=./data/raw/D1.7GB
```

An absolute path also works, for example `DATASET_DIR=D:/datasets/documents` on Windows. The directory is mounted read-only at `/app/data`; keep the server's `DATA_DIR` set to `/app/data`.

Apply the change and wait for indexing:

```sh
docker compose up -d --force-recreate server
docker compose logs -f server
```

Check `/api/stats` for the indexed document count. To return to the demo, remove the override and recreate the server.

## CLI and API

With the server running:

```sh
docker compose exec server /app/build/search "computer" keyword
docker compose exec server /app/build/search "computer" llm
```

| Method | Endpoint | Purpose |
| --- | --- | --- |
| GET | `/api/health` | Server and Ollama readiness |
| GET | `/api/stats` | Current index statistics |
| GET / POST | `/api/search` | Keyword or LLM-expanded search |
| POST | `/api/index` | Rebuild with 1-128 worker threads |
| WebSocket | `/ws/search` | Query expansion and search stages |

For `POST /api/search`, send JSON with `Content-Type: application/json`:

```json
{"query":"computer","mode":"keyword"}
```

Use `"mode":"llm"` for query expansion. To rebuild, send `{"threads":4}` to `/api/index`. A second simultaneous rebuild returns HTTP `409`.

## Tests

Run from the repository root with the demo dataset and server running:

```powershell
.\scripts\tests\search-functional.ps1
.\scripts\tests\index-thread-safety.ps1
```

The thread-safety script compiles the current sources in a temporary Docker container and creates its own test documents. It checks collisions, resizing, concurrent readers and writers, returned copies, repeated rebuilds, concurrent searches, and long-chain destruction.

More checks are available in [`scripts/tests/`](scripts/tests/).

## Benchmarks

Charts are based on saved measurements in `results/`. Results depend on the machine, dataset, and workload.

### Parallel Indexing

![Index build time](results/plots/index-build-time.png)

![Index build speedup](results/plots/index-build-speedup.png)

### Concurrent Search

![Search throughput](results/plots/search-load-throughput.png)

[Latency chart](results/plots/search-load-latency.png) · [Failure-rate chart](results/plots/search-load-errors.png) · [Measurement CSV files](results/)

### Reproduce Measurements

Select your dataset first. For the indexing benchmark, stop the services and pass the actual document count:

```powershell
docker compose stop server ollama
.\scripts\tests\index-benchmark.ps1 -ExpectedDocuments 2770
```

For the search load test, start the services, wait for indexing, and set `EXPECTED_DOCUMENTS` in `scripts/tests/search-load-test.py` to your dataset's document count:

```sh
docker compose up -d
python scripts/tests/search-load-test.py
```

To generate English charts from existing or new results, set `SUMMARY_PATH` and `RAW_PATH` in each plotting script to the matching CSV files, then run:

```sh
python -m pip install matplotlib
python scripts/tests/plot-index-benchmark.py
python scripts/tests/plot-search-load.py
```

Charts are written to `results/plots/`. Plotting existing CSV files does not require the server or another test run.

## Project Layout

| Directory | Contents |
| --- | --- |
| `src/` | C++ server, inverted index, hash table, and thread pool |
| `cli/` | Command-line client |
| `web/` | Web interface |
| `data/functional/` | Five-document demo dataset |
| `diagrams/` | Deployment, data structures, and sequence diagrams |
| `docs/screenshots/` | Interface screenshots |
| `scripts/tests/` | Tests, benchmarks, and plotting scripts |
| `results/` | Measurement CSV files and generated charts |
