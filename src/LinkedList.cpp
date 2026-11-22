#include "LinkedList.h"
#include <utility>

HashNode::HashNode(const std::string& termValue, Posting posting, HashNode* nextNode)
    : term(termValue), next(nextNode)
{
    postings.push_back(std::move(posting));
}

LinkedList::~LinkedList()
{
    while (head_ != nullptr)
    {
        HashNode* node = head_;
        head_ = head_->next;
        delete node;
    }
}

HashNode* LinkedList::find(const std::string& term)
{
    HashNode* node = head_;
    while (node != nullptr)
    {
        if (node->term == term)
        {
            return node;
        }
        node = node->next;
    }
    return nullptr;
}

const HashNode* LinkedList::find(const std::string& term) const
{
    const HashNode* node = head_;
    while (node != nullptr)
    {
        if (node->term == term)
        {
            return node;
        }
        node = node->next;
    }
    return nullptr;
}

bool LinkedList::addPosting(const std::string& term, Posting posting)
{
    HashNode* node = find(term);
    if (node != nullptr)
    {
        node->postings.push_back(std::move(posting));
        return false; // Термін уже був у таблиці.
    }

    head_ = new HashNode(term, std::move(posting), head_);
    return true; // Додано новий термін.
}

HashNode* LinkedList::extractFirst()
{
    if (head_ == nullptr)
    {
        return nullptr;
    }

    HashNode* node = head_;
    head_ = node->next;
    node->next = nullptr;
    return node;
}

void LinkedList::insertFirst(HashNode* node)
{
    node->next = head_;
    head_ = node;
}
