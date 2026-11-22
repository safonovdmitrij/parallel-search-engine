#include "HashTable.h"
#include <limits>
#include <mutex>
#include <stdexcept>
#include <utility>

HashTable::HashTable(std::size_t bucketCount)
    : bucketCount_(bucketCount)
{
    if (bucketCount_ == 0)
    {
        throw std::invalid_argument("Bucket count must be greater than zero.");
    }
    buckets_ = new Bucket[bucketCount_];
}

HashTable::~HashTable()
{
    delete[] buckets_;
}

std::size_t HashTable::hash(const std::string& term) const
{
    std::size_t value = 0;
    for (unsigned char character : term)
    {
        value = value * 31 + character;
    }
    return value;
}

void HashTable::addPosting(const std::string& term, Posting posting)
{
    bool needsResize = false;
    {
        std::shared_lock tableLock(tableMutex_);
        const std::size_t index = hash(term) % bucketCount_;
        Bucket& bucket = buckets_[index];
        std::unique_lock bucketLock(bucket.mutex);

        if (bucket.terms.addPosting(term, std::move(posting)))
        {
            const std::size_t count = ++termsCount_;
            needsResize = count > bucketCount_;
        }
    } // Звільняємо блокування кошика й таблиці перед розширенням.

    if (needsResize)
    {
        resizeIfNeeded();
    }
}

std::vector<Posting> HashTable::getPostings(const std::string& term) const
{
    std::shared_lock tableLock(tableMutex_);
    const std::size_t index = hash(term) % bucketCount_;
    const Bucket& bucket = buckets_[index];
    std::shared_lock bucketLock(bucket.mutex);

    const HashNode* node = bucket.terms.find(term);
    if (node == nullptr)
    {
        return {};
    }
    return node->postings; // Незалежна копія, яку безпечно читати після повернення.
}

std::vector<DocumentId> HashTable::getDocumentIds(const std::string& term) const
{
    std::shared_lock tableLock(tableMutex_);
    const std::size_t index = hash(term) % bucketCount_;
    const Bucket& bucket = buckets_[index];
    std::shared_lock bucketLock(bucket.mutex);

    const HashNode* node = bucket.terms.find(term);
    std::vector<DocumentId> ids;
    if (node != nullptr)
    {
        ids.reserve(node->postings.size());
        for (const Posting& posting : node->postings)
        {
            ids.push_back(posting.documentId);
        }
    }
    return ids; // Для пошуку достатньо ID, усі позиції копіювати не потрібно.
}

void HashTable::resizeIfNeeded()
{
    std::unique_lock tableLock(tableMutex_);
    const std::size_t count = termsCount_.load();
    if (count <= bucketCount_)
    {
        return;
    }

    std::size_t newCount = bucketCount_;
    while (count > newCount)
    {
        if (newCount > std::numeric_limits<std::size_t>::max() / 2)
        {
            throw std::length_error("Hash table capacity overflow.");
        }
        newCount *= 2;
    }

    Bucket* newBuckets = new Bucket[newCount];
    for (std::size_t i = 0; i < bucketCount_; ++i)
    {
        HashNode* node = buckets_[i].terms.extractFirst();
        while (node != nullptr)
        {
            const std::size_t index = hash(node->term) % newCount;
            newBuckets[index].terms.insertFirst(node);
            node = buckets_[i].terms.extractFirst();
        }
    }

    delete[] buckets_;
    buckets_ = newBuckets;
    bucketCount_ = newCount;
}

std::size_t HashTable::getTermsCount() const
{
    return termsCount_.load();
}

std::size_t HashTable::getBucketCount() const
{
    std::shared_lock tableLock(tableMutex_);
    return bucketCount_;
}
