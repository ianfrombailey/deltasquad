// qhull's sets (qset.c)

#include <cstring>

#include "Qhull.h"

// 0x001d3d90
void qh_setaddnth(setT** setp, int nth, void* newelem)
{
    int* sizep;
    if (!*setp || !*(sizep = SETsizeaddr_(*setp)))
    {
        qh_setlarger(setp);
        sizep = SETsizeaddr_(*setp);
    }
    const int oldsize = *sizep - 1;
    if (nth < 0 || nth > oldsize)
    {
        fprintf(qhmem.ferr, "qhull internal error (qh_setaddnth): nth %d is out-of-bounds for set:\n", nth);
        qh_setprint(qhmem.ferr, "", *setp);
        qh_errexit(qhmem_ERRqhull, nullptr, nullptr);
    }
    (*sizep)++;
    void** oldp = &(*setp)->e[oldsize].p;
    void** newp = oldp + 1;
    for (int i = oldsize - nth + 1; i--;)
        *(newp--) = *(oldp--);
    *newp = newelem;
}

// 0x001d3e40
void qh_setappend(setT** setp, void* newelem)
{
    if (!newelem)
        return;
    int* sizep;
    if (!*setp || !*(sizep = SETsizeaddr_(*setp)))
    {
        qh_setlarger(setp);
        sizep = SETsizeaddr_(*setp);
    }
    void** endp = &(*setp)->e[(*sizep)++ - 1].p;
    *endp = newelem;
    *(++endp) = nullptr;
}

// 0x001d3e90
void qh_setappend_set(setT** setp, setT* setA)
{
    if (!setA)
        return;
    const int sizeA = SETreturnsize_(setA);
    if (!*setp)
        *setp = qh_setnew(sizeA);
    int* sizep = SETsizeaddr_(*setp);
    int size = *sizep;
    if (!size)
        size = (*setp)->maxsize;
    else
        size--;
    if (size + sizeA > (*setp)->maxsize)
    {
        setT* oldset = *setp;
        *setp = qh_setcopy(oldset, sizeA);
        qh_setfree(&oldset);
        sizep = SETsizeaddr_(*setp);
    }
    *sizep = size + sizeA + 1;
    if (sizeA > 0)
        memcpy(&(*setp)->e[size].p, &setA->e[0].p, SETelemsize * (sizeA + 1));
}

// 0x001d3f40
void qh_setappend2ndlast(setT** setp, void* newelem)
{
    int* sizep;
    if (!*setp || !*(sizep = SETsizeaddr_(*setp)))
    {
        qh_setlarger(setp);
        sizep = SETsizeaddr_(*setp);
    }
    void** endp = &(*setp)->e[(*sizep)++ - 1].p;
    void** lastp = endp - 1;
    *(endp++) = *lastp;
    *endp = nullptr;
    *lastp = newelem;
}

// 0x001d3900
void qh_setcheck(setT* set, const char* tname, int id)
{
    if (!set)
        return;
    const int size = SETreturnsize_(set);
    const int maxsize = set->maxsize;
    int waserr = 0;
    if (size > maxsize || !maxsize)
    {
        fprintf(qhmem.ferr, "qhull internal error (qh_setcheck): actual size %d of %s%d is greater than max size %d\n", size, tname, id,
                maxsize);
        waserr = 1;
    }
    else if (set->e[size].p)
    {
        // the size and maxsize are printed the wrong way round
        fprintf(qhmem.ferr, "qhull internal error (qh_setcheck): %s%d (size %d max %d) is not null terminated.\n", tname, id, maxsize,
                size - 1);
        waserr = 1;
    }
    if (waserr)
    {
        qh_setprint(qhmem.ferr, "ERRONEOUS", set);
        qh_errexit(qhmem_ERRqhull, nullptr, nullptr);
    }
}

// 0x001d39a0. drops the null elements.
void qh_setcompact(setT* set)
{
    if (!set)
        return;
    const int size = SETreturnsize_(set);
    void** firstp = &set->e[0].p;
    void** destp = firstp;
    void** elemp = firstp;
    void** endp = destp + size;
    while (1)
    {
        if (!(*destp++ = *elemp++))
        {
            destp--;
            if (elemp > endp)
                break;
        }
    }
    qh_settruncate(set, static_cast<int>(destp - firstp));
}

// 0x001d39f0
setT* qh_setcopy(setT* set, int extra)
{
    if (extra < 0)
        extra = 0;
    const int size = SETreturnsize_(set);
    setT* newset = qh_setnew(size + extra);
    *SETsizeaddr_(newset) = size + 1;
    memcpy(&newset->e[0].p, &set->e[0].p, SETelemsize * (size + 1));
    return newset;
}

// 0x001d3170. the last element takes the deleted one's place.
void* qh_setdel(setT* set, void* oldelem)
{
    if (!set)
        return nullptr;
    void** elemp = &set->e[0].p;
    while (*elemp != oldelem && *elemp)
        elemp++;
    if (*elemp)
    {
        int* sizep = SETsizeaddr_(set);
        if (!(*sizep)--)
            *sizep = set->maxsize;
        void** lastp = &set->e[*sizep - 1].p;
        *elemp = *lastp;
        *lastp = nullptr;
        return oldelem;
    }
    return nullptr;
}

// 0x001d31d0
void* qh_setdellast(setT* set)
{
    if (!set || !set->e[0].p)
        return nullptr;
    int* sizep = SETsizeaddr_(set);
    void* returnvalue;
    if (const int setsize = *sizep)
    {
        returnvalue = set->e[setsize - 2].p;
        set->e[setsize - 2].p = nullptr;
        (*sizep)--;
    }
    else
    {
        const int maxsize = set->maxsize;
        returnvalue = set->e[maxsize - 1].p;
        set->e[maxsize - 1].p = nullptr;
        *sizep = maxsize;
    }
    return returnvalue;
}

// 0x001d3a50
void* qh_setdelnth(setT* set, int nth)
{
    void** elemp = &set->e[nth].p;
    int* sizep = SETsizeaddr_(set);
    if (!(*sizep)--)
        *sizep = set->maxsize;
    if (nth < 0 || nth >= *sizep)
    {
        fprintf(qhmem.ferr, "qhull internal error (qh_setaddnth): nth %d is out-of-bounds for set:\n", nth);
        qh_setprint(qhmem.ferr, "", set);
        qh_errexit(qhmem_ERRqhull, nullptr, nullptr);
    }
    void** lastp = &set->e[*sizep - 1].p;
    void* elem = *elemp;
    *elemp = *lastp;
    *lastp = nullptr;
    return elem;
}

// 0x001d3ad0. keeps the order.
void* qh_setdelnthsorted(setT* set, int nth)
{
    int* sizep = SETsizeaddr_(set);
    if (nth < 0 || (*sizep && nth >= *sizep - 1) || nth >= set->maxsize)
    {
        fprintf(qhmem.ferr, "qhull internal error (qh_setaddnth): nth %d is out-of-bounds for set:\n", nth);
        qh_setprint(qhmem.ferr, "", set);
        qh_errexit(qhmem_ERRqhull, nullptr, nullptr);
    }
    void** newp = &set->e[nth].p;
    void* elem = *newp;
    void** oldp = newp + 1;
    while ((*(newp++) = *(oldp++)))
        ;
    if (!(*sizep)--)
        *sizep = set->maxsize;
    return elem;
}

// 0x001d3210. keeps the order.
void* qh_setdelsorted(setT* set, void* oldelem)
{
    if (!set)
        return nullptr;
    void** newp = &set->e[0].p;
    while (*newp != oldelem && *newp)
        newp++;
    if (*newp)
    {
        void** oldp = newp + 1;
        while ((*(newp++) = *(oldp++)))
            ;
        int* sizep = SETsizeaddr_(set);
        if (!(*sizep)--)
            *sizep = set->maxsize;
        return oldelem;
    }
    return nullptr;
}

// 0x001d3270
int qh_setequal(setT* setA, setT* setB)
{
    const int sizeA = SETreturnsize_(setA);
    const int sizeB = SETreturnsize_(setB);
    if (sizeA != sizeB)
        return 0;
    if (!sizeA)
        return 1;
    return !memcmp(&setA->e[0].p, &setB->e[0].p, sizeA * SETelemsize);
}

// 0x001d32d0. equal apart from one element of each; a null skipelemB skips the first element that differs.
int qh_setequal_except(setT* setA, void* skipelemA, setT* setB, void* skipelemB)
{
    void** elemA = &setA->e[0].p;
    void** elemB = &setB->e[0].p;
    int skip = 0;
    while (1)
    {
        if (*elemA == skipelemA)
        {
            skip++;
            elemA++;
        }
        if (skipelemB)
        {
            if (*elemB == skipelemB)
            {
                skip++;
                elemB++;
            }
        }
        else if (*elemA != *elemB)
        {
            skip++;
            if (!(skipelemB = *elemB++))
                return 0;
        }
        if (!*elemA)
            break;
        if (*elemA++ != *elemB++)
            return 0;
    }
    if (skip != 2 || *elemB)
        return 0;
    return 1;
}

// 0x001d3350
int qh_setequal_skip(setT* setA, int skipA, setT* setB, int skipB)
{
    void** elemA = &setA->e[0].p;
    void** elemB = &setB->e[0].p;
    void** skipAp = &setA->e[skipA].p;
    void** skipBp = &setB->e[skipB].p;
    while (1)
    {
        if (elemA == skipAp)
            elemA++;
        if (elemB == skipBp)
            elemB++;
        if (!*elemA)
            break;
        if (*elemA++ != *elemB++)
            return 0;
    }
    return !*elemB;
}

// 0x001d33b0
void qh_setfree(setT** setp)
{
    if (*setp)
    {
        const int size = static_cast<int>(sizeof(setT)) + (*setp)->maxsize * SETelemsize;
        if (size <= qhmem.LASTsize)
            qh_memfree_(*setp, size);
        else
            qh_memfree(*setp, size);
        *setp = nullptr;
    }
}

// 0x001d3410. frees only a set too big for the free lists.
void qh_setfreelong(setT** setp)
{
    if (*setp)
    {
        const int size = static_cast<int>(sizeof(setT)) + (*setp)->maxsize * SETelemsize;
        if (size > qhmem.LASTsize)
        {
            qh_memfree(*setp, size);
            *setp = nullptr;
        }
    }
}

// 0x001d3440
int qh_setin(setT* set, void* setelem)
{
    for (void **elemp = qh_setelems<void>(set), *elem; (elem = *elemp++);)
    {
        if (elem == setelem)
            return 1;
    }
    return 0;
}

// 0x001d3470
int qh_setindex(setT* set, void* atelem)
{
    const int size = SETreturnsize_(set);
    if (size > set->maxsize)
        return -1;
    void** elem = &set->e[0].p;
    for (int i = 0; i < size; i++)
    {
        if (*elem++ == atelem)
            return i;
    }
    return -1;
}

// 0x001d3b60. doubles the set, fixing it up on the temporary stack.
void qh_setlarger(setT** oldsetp)
{
    setT* newset;
    if (*oldsetp)
    {
        setT* oldset = *oldsetp;
        const int size = SETreturnsize_(oldset);
        qhmem.cntlarger++;
        qhmem.totlarger += size + 1;
        newset = qh_setnew(2 * size);
        memcpy(&newset->e[0].p, &oldset->e[0].p, (size + 1) * SETelemsize);
        *SETsizeaddr_(newset) = size + 1;
        for (setT **setp = qh_setelems<setT>(qhmem.tempstack), *set; (set = *setp++);)
        {
            if (set == oldset)
                *(setp - 1) = newset;
        }
        qh_setfree(oldsetp);
    }
    else
    {
        newset = qh_setnew(3);
    }
    *oldsetp = newset;
}

// 0x001d34c0
void* qh_setlast(setT* set)
{
    if (set)
    {
        const int size = *SETsizeaddr_(set);
        if (!size)
            return set->e[set->maxsize - 1].p;
        if (size > 1)
            return set->e[size - 2].p;
    }
    return nullptr;
}

// 0x001d34f0. a short set takes all the room its free list size gives.
setT* qh_setnew(int setsize)
{
    if (!setsize)
        setsize++;
    const int size = static_cast<int>(sizeof(setT)) + setsize * SETelemsize;
    setT* set;
    if (static_cast<unsigned>(size) <= static_cast<unsigned>(qhmem.LASTsize))
    {
        set = static_cast<setT*>(qh_memalloc_(size));
        const int sizereceived = qhmem.sizetable[qhmem.indextable[size]];
        if (sizereceived > size)
            setsize += (sizereceived - size) / SETelemsize;
    }
    else
    {
        set = static_cast<setT*>(qh_memalloc(size));
    }
    set->maxsize = setsize;
    set->e[setsize].i = 1;
    set->e[0].p = nullptr;
    return set;
}

// 0x001d3c20. a copy of the first size elements without the nth, with prepend empty slots in front.
setT* qh_setnew_delnthsorted(setT* set, int size, int nth, int prepend)
{
    const int tailsize = size - nth - 1;
    if (tailsize < 0)
    {
        fprintf(qhmem.ferr, "qhull internal error (qh_setaddnth): nth %d is out-of-bounds for set:\n", nth);
        qh_setprint(qhmem.ferr, "", set);
        qh_errexit(qhmem_ERRqhull, nullptr, nullptr);
    }
    const int newsize = size - 1 + prepend;
    setT* newset = qh_setnew(newsize);
    newset->e[newset->maxsize].i = newsize + 1;
    void** oldp = &set->e[0].p;
    void** newp = &newset->e[0].p + prepend;
    memcpy(newp, oldp, nth * SETelemsize);
    newp += nth;
    oldp += nth;
    oldp++;
    memcpy(newp, oldp, tailsize * SETelemsize);
    newp += tailsize;
    *newp = nullptr;
    return newset;
}

// 0x001d3590
void qh_setprint(FILE* fp, const char* string, setT* set)
{
    if (!set)
    {
        fprintf(fp, "%s set is null\n", string);
        return;
    }
    int size = SETreturnsize_(set);
    fprintf(fp, "%s set=%p maxsize=%d size=%d elems=", string, static_cast<void*>(set), set->maxsize, size);
    if (size > set->maxsize)
        size = set->maxsize + 1;
    for (int k = 0; k < size; k++)
        fprintf(fp, " %p", set->e[k].p);
    fprintf(fp, "\n");
}

// 0x001d3620
void qh_setreplace(setT* set, void* oldelem, void* newelem)
{
    void** elemp = &set->e[0].p;
    while (*elemp != oldelem && *elemp)
        elemp++;
    if (*elemp)
    {
        *elemp = newelem;
    }
    else
    {
        fprintf(qhmem.ferr, "qhull internal error (qh_setreplace): elem %p not found in set\n", oldelem);
        qh_setprint(qhmem.ferr, "", set);
        qh_errexit(qhmem_ERRqhull, nullptr, nullptr);
    }
}

// 0x001d36a0
int qh_setsize(setT* set)
{
    if (!set)
        return 0;
    int size = *SETsizeaddr_(set);
    if (size)
    {
        size--;
        if (size > set->maxsize)
        {
            fprintf(qhmem.ferr, "qhull internal error (qh_setsize): current set size %d is greater than maximum size %d\n", size,
                    set->maxsize);
            qh_setprint(qhmem.ferr, "set: ", set);
            qh_errexit(qhmem_ERRqhull, nullptr, nullptr);
        }
    }
    else
    {
        size = set->maxsize;
    }
    return size;
}

// 0x001d3f90. a new set on the temporary stack.
setT* qh_settemp(int setsize)
{
    setT* newset = qh_setnew(setsize);
    qh_setappend(&qhmem.tempstack, newset);
    if (qhmem.IStracing >= 5)
        fprintf(qhmem.ferr, "qh_settemp: temp set %p of %d elements, depth %d\n", static_cast<void*>(newset), newset->maxsize,
                qh_setsize(qhmem.tempstack));
    return newset;
}

// 0x001d40f0. the set must be the top of the temporary stack.
void qh_settempfree(setT** set)
{
    if (!*set)
        return;
    setT* stackedset = qh_settemppop();
    if (stackedset != *set)
    {
        qh_settemppush(stackedset);
        fprintf(qhmem.ferr,
                "qhull internal error (qh_settempfree): set %p (size %d) was not last temporary allocated (depth %d, set %p, size %d)\n",
                static_cast<void*>(*set), qh_setsize(*set), qh_setsize(qhmem.tempstack) + 1, static_cast<void*>(stackedset),
                qh_setsize(stackedset));
        qh_errexit(qhmem_ERRqhull, nullptr, nullptr);
    }
    qh_setfree(set);
}

// 0x001d3700. frees every set on the temporary stack, then the stack.
void qh_settempfree_all()
{
    setT *set, **setp;
    for (setp = qh_setelems<setT>(qhmem.tempstack); (set = *setp++);)
        qh_setfree(&set);
    qh_setfree(&qhmem.tempstack);
}

// 0x001d3770
setT* qh_settemppop()
{
    setT* stackedset = static_cast<setT*>(qh_setdellast(qhmem.tempstack));
    if (!stackedset)
    {
        fprintf(qhmem.ferr, "qhull internal error (qh_settemppop): pop from empty temporary stack\n");
        qh_errexit(qhmem_ERRqhull, nullptr, nullptr);
    }
    if (qhmem.IStracing >= 5)
        fprintf(qhmem.ferr, "qh_settemppop: depth %d temp set %p of %d elements\n", qh_setsize(qhmem.tempstack) + 1,
                static_cast<void*>(stackedset), qh_setsize(stackedset));
    return stackedset;
}

// 0x001d4020
void qh_settemppush(setT* set)
{
    qh_setappend(&qhmem.tempstack, set);
    if (qhmem.IStracing >= 5)
        fprintf(qhmem.ferr, "qh_settemppush: depth %d temp set %p of %d elements\n", qh_setsize(qhmem.tempstack),
                static_cast<void*>(set), qh_setsize(set));
}

// 0x001d3820
void qh_settruncate(setT* set, int size)
{
    if (size < 0 || size > set->maxsize)
    {
        fprintf(qhmem.ferr, "qhull internal error (qh_settruncate): size %d out of bounds for set:\n", size);
        qh_setprint(qhmem.ferr, "", set);
        qh_errexit(qhmem_ERRqhull, nullptr, nullptr);
    }
    set->e[set->maxsize].i = size + 1;
    set->e[size].p = nullptr;
}

// 0x001d40b0
int qh_setunique(setT** set, void* elem)
{
    if (!qh_setin(*set, elem))
    {
        qh_setappend(set, elem);
        return 1;
    }
    return 0;
}

// 0x001d3880. zeroes index through size and makes size the set's size.
void qh_setzero(setT* set, int index, int size)
{
    if (index < 0 || index >= size || size > set->maxsize)
    {
        fprintf(qhmem.ferr, "qhull internal error (qh_setzero): index %d or size %d out of bounds for set:\n", index, size);
        qh_setprint(qhmem.ferr, "", set);
        qh_errexit(qhmem_ERRqhull, nullptr, nullptr);
    }
    set->e[set->maxsize].i = size + 1;
    const int count = size - index + 1;
    memset(&set->e[index].p, 0, count * SETelemsize);
}
