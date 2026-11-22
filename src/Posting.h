#ifndef POSTING_H
#define POSTING_H

#include "Document.h"
#include "TermPositions.h"
#include <vector>

struct Posting
{
    DocumentId documentId;
    std::vector<TokenPosition> positions;
};

#endif
