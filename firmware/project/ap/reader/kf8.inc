/* KF8's first FDST flow consists of repeated skeleton + fragment groups.
 * INDX key positions address the reconstructed stream, not the stored
 * stream. A fragment is inserted before the rest of the skeleton. */
typedef struct {unsigned start,length,count,insert;} piece_t;
typedef struct {piece_t *v;unsigned n;} pieces_t;
typedef struct {unsigned tag,count,fields,bytes;} value_t;

static bool number(slice_t *s,unsigned *out)
{
    uint32_t v=0;
    for(unsigned j=0;j<5 && s->n;j++){
        byte c=*s->p++;
        s->n--;
        if(v>UINT32_MAX>>7)return false;
        v=(v<<7)|(c&127);
        if(c&128){*out=v;return true;}
    }
    return false;
}

static bool index_row(slice_t row,slice_t rules,unsigned controls,bool skeleton,piece_t *piece)
{
    if(!row.n || row.p[0]+1u+controls>row.n)return false;
    unsigned key=row.p[0],pos=0,col=0,groups=0;
    if(!skeleton){
        if(!key || key>12)return false;
        for(unsigned i=1;i<=key;i++){
            unsigned digit=(unsigned)row.p[i]-'0';
            if(digit>9 || pos>(UINT32_MAX-digit)/10u)return false;
            pos=pos*10u+digit;
        }
    }
    *piece=(piece_t){.insert=pos};
    const byte *flags=row.p+1+key;
    unsigned prefix=key+1+controls;
    slice_t data={row.p+prefix,row.n-prefix};
    value_t group[32];
    for(unsigned i=0;i<rules.n;i+=4){
        const byte *r=rules.p+i;
        if(r[3]){col++;continue;}
        if(col>=controls || !r[1] || !r[2])return false;
        unsigned m=r[2],v=flags[col]&m;
        if(!v)continue;
        if(groups==32)return false;
        value_t *g=group+groups++;
        *g=(value_t){.tag=r[0],.fields=r[1]};
        if(v==m && (m&(m-1))){
            if(!number(&data,&g->bytes))return false;
        }else{
            while(!(m&1)){v>>=1;m>>=1;}
            g->count=v*g->fields;
        }
    }
    bool got_span=false,got_count=!skeleton;
    for(unsigned i=0;i<groups;i++){
        value_t g=group[i];
        if(g.bytes>data.n || g.count>data.n)return false;
        unsigned stop=data.n-g.bytes;
        for(unsigned j=0;g.bytes?data.n>stop:j<g.count;j++){
            unsigned v;
            if(!number(&data,&v))return false;
            if(g.tag==6 && j==0)piece->start=v;
            if(g.tag==6 && j==1){piece->length=v;got_span=true;}
            if(skeleton && g.tag==1 && j==0){piece->count=v;got_count=true;}
        }
        if(g.bytes && data.n!=stop)return false;
    }
    return got_span && got_count;
}
static bool index_block(palm_t *p,const byte *data,unsigned n,slice_t rules,
                        unsigned controls,bool skeleton,pieces_t *index)
{
    if(n<32 || memcmp(data,"INDX",4))return fail(p->b,DOC_DAMAGED);
    unsigned table=be32(data+20),rows=be32(data+24);
    if(rows>MAX_PIECES-index->n)return fail(p->b,DOC_LIMIT);
    if(!fits(table,4+rows*2,n) || memcmp(data+table,"IDXT",4))return fail(p->b,DOC_DAMAGED);
    if(!rows)return true;
    size_t bytes=(index->n+rows)*sizeof(piece_t);
    piece_t *new_data=index->v?doc_realloc(index->v,bytes):doc_malloc(bytes);
    if(!new_data)return fail(p->b,DOC_NOMEM);
    index->v=new_data;
    for(unsigned i=0;i<rows;i++){
        unsigned at=be16(data+table+4+2*i);
        unsigned end=i+1<rows?be16(data+table+6+2*i):table;
        if(end<=at || end>table || !index_row((slice_t){data+at,end-at},rules,controls,
                                              skeleton,index->v+index->n))return fail(p->b,DOC_DAMAGED);
        index->n++;
    }
    return true;
}
static bool read_index(palm_t *p,unsigned id,bool skeleton,pieces_t *index)
{
    unsigned n;
    byte *head=record_data(p,id,MAX_RECORD,&n);
    if(!head)return false;
    bool ok=false;
    if(n>=32 && !memcmp(head,"INDX",4)){
        unsigned at=be32(head+4),records=be32(head+24);
        if(records && records<=512 && fits(id+1,records,p->count-p->base) &&
           fits(at,12,n) && !memcmp(head+at,"TAGX",4)){
            unsigned length=be32(head+at+4),controls=be32(head+at+8);
            if(length>=16 && length<=512 && !(length%4) && fits(at,length,n) && controls && controls<=32){
                slice_t rules={head+at+12,length-12};
                ok=true;
                for(unsigned i=0;ok && i<records;i++){
                    unsigned bytes;
                    byte *data=record_data(p,id+1+i,MAX_RECORD,&bytes);
                    if(!data){ok=false;break;}
                    ok=index_block(p,data,bytes,rules,controls,skeleton,index);
                    doc_free(data);
                }
            }
        }
    }
    doc_free(head);
    return ok || fail(p->b,DOC_DAMAGED);
}
static bool assemble(palm_t *p,byte *text,unsigned bytes,pieces_t skeletons,pieces_t fragments)
{
    unsigned fid=0,edge=0;
    builder_t *b=p->b;
    for(unsigned i=0;i<skeletons.n;i++){
        piece_t doc=skeletons.v[i];
        if(doc.start<edge || !fits(doc.start,doc.length,bytes) || !fits(fid,doc.count,fragments.n))
            return fail(b,DOC_DAMAGED);
        unsigned front=doc.start,end=doc.start+doc.length;
        for(unsigned j=0;j<doc.count;j++){
            unsigned len=fragments.v[fid+j].length;
            if(!fits(end,len,bytes))return fail(b,DOC_DAMAGED);
            end+=len;
        }
        unsigned total=end-front;
        if(!total){edge=end;continue;}
        byte *page=allocate(b,total);
        if(!page)return false;
        unsigned cursor=0,dest=0,part=front+doc.length;
        bool ok=true;
        for(unsigned j=0;j<doc.count;j++){
            piece_t fragment=fragments.v[fid++];
            if(fragment.insert<front+dest){ok=false;break;}
            unsigned span=fragment.insert-front-dest;
            if(!fits(cursor,span,doc.length)){ok=false;break;}
            memcpy(page+dest,text+front+cursor,span);
            cursor+=span;
            dest+=span;
            memcpy(page+dest,text+part,fragment.length);
            part+=fragment.length;
            dest+=fragment.length;
        }
        if(ok){
            memcpy(page+dest,text+front+cursor,doc.length-cursor);
            if(!valid_utf8(page,total))ok=fail(b,DOC_ENCODING);
            else ok=markup(b,page,total,DOC_AZW3);
        }
        doc_free(page);
        if(!ok)return fail(b,DOC_DAMAGED);
        edge=end;
    }
    return (skeletons.n && fid==fragments.n) || fail(b,DOC_DAMAGED);
}
static bool kf8(palm_t *p,const header_t *h,byte *raw,unsigned length)
{
    if(h->fdst && h->fdst!=UINT32_MAX){
        byte head[20];
        if(record_len(p,h->fdst)<sizeof head ||
           !fetch(p->b,p->offset[p->base+h->fdst],head,sizeof head) ||
           memcmp(head,"FDST",4) || be32(head+4)!=12 || !be32(head+8) ||
           be32(head+12) || be32(head+16)>length)return fail(p->b,DOC_DAMAGED);
        length=be32(head+16);
    }
    if(h->skeletons==UINT32_MAX && h->fragments==UINT32_MAX)
        return markup(p->b,raw,length,DOC_AZW3);
    pieces_t skeletons={0},fragments={0};
    bool ok=read_index(p,h->skeletons,true,&skeletons) &&
        (h->fragments==UINT32_MAX || read_index(p,h->fragments,false,&fragments)) &&
        assemble(p,raw,length,skeletons,fragments);
    if(skeletons.v)doc_free(skeletons.v);
    if(fragments.v)doc_free(fragments.v);
    return ok;
}
