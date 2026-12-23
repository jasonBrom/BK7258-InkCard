/* Publisher navigation is optional. Never turn an unsupported or broken
 * sidecar into a failure to open the body. Only local ZIP members resolve. */
static byte *sidecar(archive_t *a,const byte *rec,unsigned limit,unsigned *n)
{
    if(!rec || a->b->error || a->b->preview)return NULL;
    unsigned budget=a->budget;
    byte *p=extract(a,rec,limit,n);
    a->b->error=DOC_OK;
    a->budget=budget;
    return p;
}
static void link_destination(archive_t *a,const char *dir,slice_t href,const char *title)
{
    if(!title[0] || !href.n || a->b->out->link_cut)return;
    strcpy(a->name,dir);
    if(!relative_to(a,href,(unsigned)strlen(dir)))return;
    const byte *rec=find(a,a->name);
    if(!rec)return;
    char fragment[56]={0};
    const byte *hashmark=memchr(href.p,'#',href.n);
    if(hashmark){
        unsigned left=(unsigned)(href.p+href.n-hashmark-1);
        if(left && !unescape((slice_t){hashmark+1,left},fragment,sizeof fragment))return;
        unsigned j=0;
        for(unsigned i=0;fragment[i];i++){
            unsigned c=(byte)fragment[i];
            if(c=='%'){
                int hi=hexit((byte)fragment[++i]);
                if(hi<0)return;
                int lo=hexit((byte)fragment[++i]);
                if(lo<0 || !(c=(unsigned)(hi*16+lo)))return;
            }
            fragment[j++]=(char)c;
        }
        fragment[j]=0;
    }
    doc_link_t *v=doc_new_link(a->b);
    if(!v)return;
    v->member=(unsigned)(rec-a->dir);
    strcpy(v->label,title);
    strcpy(v->fragment,fragment);
}
static void read_nav(archive_t *a,slice_t href,bool ncx)
{
    if(!href.n || !resolve(a,href))return;
    unsigned n;
    byte *p=sidecar(a,find(a,a->name),256u*1024u,&n);
    if(!p)return;
    char *dir=doc_malloc(PATH_BYTES);
    if(!dir){doc_free(p);return;}
    strcpy(dir,a->name);
    char *last=strrchr(dir,'/');
    if(last)last[1]=0;else dir[0]=0;
    xml_t xml={p,n,0,false};
    tag_t t;
    char title[DOC_LINK_LABEL]={0};
    bool in=false,label=false;
    slice_t url={0};
    while(!a->b->out->link_cut && next_tag(&xml,&t)){
        if(t.text.n){
            if(label){
                size_t used=strlen(title);
                metadata(title+used,sizeof title-(unsigned)used,t.text);
            }
            continue;
        }
        if(tag_is(t.name,ncx?"navmap":"nav")){
            in=!t.end && !t.empty && (ncx || token(attribute(t,"type"),"toc") ||
                token(attribute(t,"role"),"doc-toc"));
            label=false;
        }else if(in && ncx){
            if(tag_is(t.name,"navpoint")){title[0]=0;label=false;}
            if(tag_is(t.name,"navlabel"))label=!t.end && !t.empty;
            if(!t.end && tag_is(t.name,"content")){
                link_destination(a,dir,attribute(t,"src"),title);
                title[0]=0;
            }
        }else if(in && tag_is(t.name,"a")){
            if(!t.end){
                url=attribute(t,"href");
                title[0]=0;label=!t.empty;
            }else if(label){
                link_destination(a,dir,url,title);
                label=false;
            }
        }
    }
    doc_free(dir);doc_free(p);
}
static void assign_member(archive_t *a,const byte *rec,unsigned group)
{
    builder_t *b=a->b;
    document_t *d=b->out;
    b->member=(unsigned)(rec-a->dir);
    for(unsigned i=0;i<d->link_count;i++){
        doc_link_t *v=d->links+i;
        if(v->member!=b->member || v->part!=UINT16_MAX)continue;
        v->part=(uint16_t)group;
        if(group==b->window->index && !v->fragment[0])v->offset=d->length;
    }
}
static void word_metadata(archive_t *a)
{
    unsigned n;
    byte *p=sidecar(a,find(a,"docProps/core.xml"),65536,&n);
    if(!p)return;
    xml_t xml={p,n,0,false};
    document_t *d=a->b->out;
    tag_t t;
    unsigned meta=0;
    while(next_tag(&xml,&t)){
        if(t.text.n){
            if(meta==1)metadata(d->title,sizeof d->title,t.text);
            if(meta==2)metadata(d->author,sizeof d->author,t.text);
        }else meta=t.end?0:tag_is(t.name,"title")?1:tag_is(t.name,"creator")?2:0;
    }
    doc_free(p);
}
