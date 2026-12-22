#pragma once
#include "internal.h"
#include <zlib.h>
static voidpf znew(voidpf context,uInt n,uInt size)
{
    (void)context;
    if(!size || n>1024u*1024u/size)return NULL;
    void *p=doc_malloc(n*size);
    if(p)memset(p,0,n*size);
    return p;
}
static void zdelete(voidpf ctx,voidpf p){(void)ctx;if(p)doc_free(p);}
