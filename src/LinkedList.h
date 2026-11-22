#ifndef LINKEDLIST_H
#define LINKEDLIST_H

#include "Posting.h"
#include <string>
#include <vector>

struct HashNode
{
    std::string term;
    std::vector<Posting> postings;
    HashNode* next;

    HashNode(const std::string& term, Posting posting, HashNode* next);
};


class LinkedList
{
public:
    LinkedList() = default;
    ~LinkedList();

    LinkedList(const LinkedList&) = delete;
    LinkedList& operator=(const LinkedList&) = delete;

    HashNode* find(const std::string& term);
    const HashNode* find(const std::string& term) const;
    bool addPosting(const std::string& term, Posting posting);

    HashNode* extractFirst();
    void insertFirst(HashNode* node);

private:
    HashNode* head_ = nullptr;
};

#endif
