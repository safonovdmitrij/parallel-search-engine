#include "HashTable.h"
#include "IndexService.h"
#include "LinkedList.h"

#include <algorithm>
#include <atomic>
#include <barrier>
#include <chrono>
#include <exception>
#include <filesystem>
#include <fstream>
#include <future>
#include <iostream>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

namespace
{
    void check(bool passed, std::string_view message)
    {
        if (!passed)
        {
            throw std::runtime_error(std::string(message));
        }
    }

    class ConcurrentErrors
    {
    public:
        template<typename Operation>
        void run(Operation operation)
        {
            try { operation(); }
            catch (...)
            {
                std::lock_guard<std::mutex> lock(mutex_);
                if (!error_) { error_ = std::current_exception(); }
            }
        }

        void rethrow() const
        {
            if (error_) { std::rethrow_exception(error_); }
        }

    private:
        std::mutex mutex_;
        std::exception_ptr error_;
    };

    void testCollisionsAndGrowth()
    {
        HashTable table(64);
        // For hash = hash * 31 + character, "ab" and "bC" collide.
        table.addPosting("ab", Posting{1, {0, 2}});
        table.addPosting("bC", Posting{2, {1}});
        check(table.getDocumentIds("ab") == std::vector<DocumentId>{1}, "Collision mixed up keys");
        check(table.getDocumentIds("bC") == std::vector<DocumentId>{2}, "Collision mixed up keys");
        table.addPosting("ab", Posting{3, {4}});
        check(table.getTermsCount() == 2, "Existing term changed term count");
        for (std::size_t i = 0; i < 5000; ++i)
        {
            table.addPosting("term" + std::to_string(i), Posting{i, {3}});
        }
        check(table.getTermsCount() == 5002 && table.getBucketCount() >= 5002,
              "Growth did not preserve term count/load factor");
        for (std::size_t i = 0; i < 5000; ++i)
        {
            const auto postings = table.getPostings("term" + std::to_string(i));
            check(postings.size() == 1 && postings[0].documentId == i
                  && postings[0].positions == std::vector<TokenPosition>{3}, "Rehash lost positions");
        }
        check(table.getDocumentIds("ab") == std::vector<DocumentId>({1, 3}), "Rehash lost an append");
        check(table.getPostings("missing").empty() && table.getDocumentIds("missing").empty(),
              "Missing term must return an empty result");
        bool rejected = false;
        try { HashTable invalid(0); }
        catch (const std::invalid_argument&) { rejected = true; }
        check(rejected, "Zero-bucket table was accepted");
    }

    void testIndependentCopies()
    {
        HashTable table(2);
        table.addPosting("cat", Posting{1, {0, 2}});
        auto snapshot = table.getPostings("cat");
        const auto ids = table.getDocumentIds("cat");
        auto writer = std::async(std::launch::async, [&]()
        {
            table.addPosting("cat", Posting{2, {3}});
            for (std::size_t i = 0; i < 1000; ++i)
            {
                table.addPosting("new" + std::to_string(i), Posting{i, {1}});
            }
        });
        writer.get();
        check(snapshot.size() == 1 && ids == std::vector<DocumentId>{1},
              "Writer/rehash changed a returned copy");
        snapshot[0].positions[0] = 99;
        const auto current = table.getPostings("cat");
        check(current.size() == 2 && current[0].positions[0] == 0,
              "Modifying a returned copy changed the index");
    }

    void testConcurrentIndexingAndReading()
    {
        constexpr std::size_t writers = 8;
        constexpr std::size_t perWriter = 1000;
        constexpr std::size_t readers = 2;
        InvertedIndex index;
        ConcurrentErrors errors;
        std::atomic<std::size_t> finished{0};
        std::barrier start(static_cast<std::ptrdiff_t>(writers + readers));
        std::vector<std::jthread> threads;
        for (std::size_t worker = 0; worker < writers; ++worker)
        {
            threads.emplace_back([&, worker]()
            {
                start.arrive_and_wait();
                errors.run([&]()
                {
                    for (std::size_t i = 0; i < perWriter; ++i)
                    {
                        const auto id = worker * perWriter + i;
                        TermPositions positions;
                        positions["common"] = {0, 2};
                        positions["term" + std::to_string(id)] = {3};
                        index.addDocument(id, std::move(positions));
                    }
                });
                ++finished;
            });
        }
        for (std::size_t reader = 0; reader < readers; ++reader)
        {
            threads.emplace_back([&]()
            {
                start.arrive_and_wait();
                errors.run([&]()
                {
                    for (int round = 0; round < 100 || finished.load() < writers; ++round)
                    {
                        const auto ids = index.getDocumentIds("common");
                        for (DocumentId id : ids)
                        {
                            check(id < writers * perWriter, "Reader observed an invalid ID");
                        }
                        check(index.getDocumentsCount() <= writers * perWriter,
                              "Invalid document count");
                        std::this_thread::sleep_for(std::chrono::microseconds(25));
                    }
                });
            });
        }
        for (auto& thread : threads) { thread.join(); }
        errors.rethrow();
        check(index.getDocumentsCount() == writers * perWriter, "Lost documents");
        const auto ids = index.getDocumentIds("common");
        check(ids.size() == writers * perWriter, "Lost common postings");
        std::vector<bool> seen(writers * perWriter, false);
        for (DocumentId id : ids)
        {
            check(id < seen.size() && !seen[id], "Duplicate or invalid document ID");
            seen[id] = true;
        }
        for (std::size_t id = 0; id < writers * perWriter; ++id)
        {
            const auto postings = index.getPostings("term" + std::to_string(id));
            check(postings.size() == 1 && postings[0].documentId == id
                  && postings[0].positions == std::vector<TokenPosition>{3}, "Lost unique positions");
        }
        InvertedIndex empty;
        empty.addDocument(0, {});
        check(empty.getDocumentsCount() == 1 && empty.getDocumentIds("missing").empty(),
              "Empty document semantics changed");
    }

    struct Fixture
    {
        std::filesystem::path directory;

        Fixture()
        {
            const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
            for (int attempt = 0; attempt < 100; ++attempt)
            {
                auto candidate = std::filesystem::temp_directory_path()
                    / ("parallel-index-test-" + std::to_string(stamp) + "-"
                       + std::to_string(attempt));
                if (std::filesystem::create_directory(candidate))
                {
                    directory = std::move(candidate);
                    break;
                }
            }
            check(!directory.empty(), "Cannot create test fixture directory");
            const std::vector<std::string> documents = {
                "Cat dog cat.", "DOG bird.", "Bird fish.",
                "Computer parallel computing.", "123 cat!"
            };
            for (std::size_t i = 0; i < documents.size(); ++i)
            {
                std::ofstream file(directory / ("0" + std::to_string(i + 1) + ".txt"));
                file << documents[i];
                check(static_cast<bool>(file), "Cannot write test document");
            }
        }

        ~Fixture()
        {
            std::error_code error;
            std::filesystem::remove_all(directory, error);
        }
    };

    std::string signature(const std::vector<SearchResult>& results)
    {
        std::string value;
        for (const auto& result : results)
        {
            if (!value.empty()) { value += ','; }
            value += result.filename + ':' + std::to_string(result.matchedTerms.size());
            check(!result.snippet.empty(), "Document snippet is missing");
        }
        return value;
    }

    void testServiceAndRepeatedRebuilds()
    {
        Fixture fixture;
        DataLoader loader(fixture.directory);
        TextProcessor processor;
        IndexService service(loader, processor);
        const std::vector<std::pair<std::string, std::string>> cases = {
            {"cat", "01.txt:1,05.txt:1"},
            {"cat dog", "01.txt:2,02.txt:1,05.txt:1"},
            {"CAT!!!", "01.txt:1,05.txt:1"},
            {"cat cat dog", "01.txt:2,02.txt:1,05.txt:1"},
            {"bird", "02.txt:1,03.txt:1"},
            {"123", "05.txt:1"}, {"elephant", ""}, {"!!!", ""}
        };
        for (int workers : {1, 2, 4, 12})
        {
            for (int run = 0; run < 2; ++run)
            {
                const auto stats = service.rebuild(workers);
                check(stats && stats->documents == 5 && stats->threadsUsed == workers,
                      "Rebuild statistics changed");
                for (const auto& [query, expected] : cases)
                {
                    check(signature(service.search(query)) == expected,
                          "Functional search failed: " + query);
                }
            }
        }
        ConcurrentErrors errors;
        std::barrier start(5);
        std::vector<std::jthread> threads;
        for (int reader = 0; reader < 4; ++reader)
        {
            threads.emplace_back([&]()
            {
                start.arrive_and_wait();
                errors.run([&]()
                {
                    for (int i = 0; i < 200; ++i)
                    {
                        check(signature(service.search("cat dog"))
                              == "01.txt:2,02.txt:1,05.txt:1", "Search changed during rebuild");
                    }
                });
            });
        }
        start.arrive_and_wait();
        for (int i = 0; i < 10; ++i)
        {
            const auto stats = service.rebuild(4);
            check(stats && stats->documents == 5, "Concurrent rebuild failed");
        }
        for (auto& thread : threads) { thread.join(); }
        errors.rethrow();
        for (int workers : {0, 129})
        {
            bool rejected = false;
            try { service.rebuild(workers); }
            catch (const std::invalid_argument&) { rejected = true; }
            check(rejected, "Invalid worker count accepted");
        }
    }

    void testLongChainDestruction()
    {
        LinkedList list;
        for (std::size_t i = 0; i < 50000; ++i)
        {
            list.insertFirst(new HashNode(std::to_string(i), Posting{i, {1}}, nullptr));
        }
        check(list.find("0") != nullptr, "Long chain lost its tail");
    }
}

int main()
{
    std::cout << std::unitbuf;
    try
    {
        testCollisionsAndGrowth();
        std::cout << "PASS: collisions, appends, growth, positions and missing terms\n";
        testIndependentCopies();
        std::cout << "PASS: returned copies survive concurrent writes and rehash\n";
        testConcurrentIndexingAndReading();
        std::cout << "PASS: 8 writers, 2 readers, 8000 documents\n";
        testServiceAndRepeatedRebuilds();
        std::cout << "PASS: 64 search checks, 8 rebuilds, 800 concurrent searches\n";
        testLongChainDestruction();
        std::cout << "PASS: iterative destruction of 50000 collision nodes\n";
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << "FAIL: " << error.what() << '\n';
        return 1;
    }
}
