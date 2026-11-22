$ErrorActionPreference = "Stop"

$projectDirectory = (Resolve-Path (Join-Path $PSScriptRoot "../..")).Path
$sourceDirectory = Join-Path $projectDirectory "src"
$testDirectory = $PSScriptRoot
$outputDirectory = Join-Path $projectDirectory "build/index-tests"
New-Item -ItemType Directory -Force -Path $outputDirectory | Out-Null

Push-Location $projectDirectory
try {
    # Source is mounted from the working tree, including the custom hash table.
    & docker compose run --rm --no-deps -T `
        --volume "${sourceDirectory}:/source:ro" `
        --volume "${testDirectory}:/tests:ro" `
        --volume "${outputDirectory}:/output" `
        --entrypoint g++ server `
        -std=c++20 -O2 -pthread -Wall -Wextra -Wpedantic `
        -Werror -Wno-missing-field-initializers -I/source `
        /tests/index_thread_safety.cpp `
        /source/DataLoader.cpp /source/TextProcessor.cpp `
        /source/InvertedIndex.cpp /source/HashTable.cpp /source/LinkedList.cpp `
        /source/Indexer.cpp /source/ThreadPool.cpp `
        /source/SearchService.cpp /source/IndexService.cpp `
        -o /output/index_thread_safety

    if ($LASTEXITCODE -ne 0) { throw "Index test compilation failed." }

    & docker compose run --rm --no-deps -T `
        --volume "${outputDirectory}:/test-bin:ro" `
        --entrypoint /test-bin/index_thread_safety server

    if ($LASTEXITCODE -ne 0) { throw "Index thread-safety tests failed." }
}
finally {
    Pop-Location
}
