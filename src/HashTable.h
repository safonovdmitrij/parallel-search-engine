#ifndef HASHTABLE_H
#define HASHTABLE_H

#include "LinkedList.h"
#include <atomic>
#include <cstddef>
#include <shared_mutex>
#include <string>
#include <vector>

class HashTable
{
public:
    explicit HashTable(std::size_t bucketCount = 1024);
    ~HashTable();

    HashTable(const HashTable&) = delete;
    HashTable& operator=(const HashTable&) = delete;

    void addPosting(const std::string& term, Posting posting);
    std::vector<Posting> getPostings(const std::string& term) const;
    std::vector<DocumentId> getDocumentIds(const std::string& term) const;

    std::size_t getTermsCount() const;
    std::size_t getBucketCount() const;

private:
    struct Bucket
    {
        LinkedList terms;
        mutable std::shared_mutex mutex;
    };

    std::size_t hash(const std::string& term) const;
    void resizeIfNeeded();

    Bucket* buckets_ = nullptr;
    std::size_t bucketCount_;
    std::atomic<std::size_t> termsCount_{0};

    // Спільне блокування дозволяє працювати з кошиками паралельно.
    // Виключне потрібне лише під час заміни всього масиву кошиків.
    mutable std::shared_mutex tableMutex_;
};

#endif
