/* Run the production codecs with bounded, random-access input. The Python
 * driver generates all the books in its own temporary directory. */
#include "reader/document.h"
#include "photo_files.h"
#include "jacket_tone.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
typedef struct {FILE *f;unsigned size,reads,abort_at,max_read;uint64_t bytes;} file_t;

static bool part(void *handle,uint32_t at,void *dst,unsigned n){
    file_t *src=handle;
    assert(at<=src->size && n<=src->size-at);
    if(src->max_read)assert(n<=src->max_read);
    if(++src->reads==src->abort_at)return false;
    src->bytes+=n;
    return fseek(src->f,at,SEEK_SET)==0 && fread(dst,1,n,src->f)==n;
}
static void save(const char *name,const void *data,unsigned n)
{
    FILE *file=fopen(name,"wb");
    assert(file && fwrite(data,1,n,file)==n && fclose(file)==0);
}
/* Virtual file: check every segment at the upload ceiling without a
 * half-gigabyte fixture, then seek straight back to the last segment. */
static bool synthetic(void *ctx,uint32_t at,void *dst,unsigned n)
{
    unsigned *bytes=ctx;
    assert(at<=DOC_MAX_SOURCE && n<=DOC_MAX_SOURCE-at);
    *bytes+=n;
    memset(dst,'x',n);
    if(at+n==DOC_MAX_SOURCE && n)((char *)dst)[n-1]='z';
    return true;
}
static void max_text(void)
{
    unsigned bytes=0,total=0,peak=0,count=(DOC_MAX_SOURCE+DOC_SLICE-1u)/DOC_SLICE;
    doc_source_t src={&bytes,DOC_MAX_SOURCE,synthetic};
    document_t doc;
    doc_window_t w={0};
    for(unsigned i=0;i<=count;i++){
        w=(doc_window_t){.index=i==count?count-1u:i};
        bytes=0;
        assert(doc_window(&src,DOC_TXT,&w,&doc)==DOC_OK);
        unsigned left=src.size-w.index*DOC_SLICE;
        assert(w.count==count && doc.length==(left<DOC_SLICE?left:DOC_SLICE));
        assert(doc.text[doc.length-1]==(w.index==count-1?'z':'x'));
        assert(bytes<=doc.length+3072 && doc.text[doc.length]==0);
        if(bytes>peak)peak=bytes;
        if(i<count)total+=doc.length;
        doc_release(&doc);
    }
    assert(total==DOC_MAX_SOURCE);
    src.size++;bytes=0;
    assert(doc_window(&src,DOC_TXT,&w,&doc)==DOC_LIMIT && bytes==0);
    printf("PASS virtual TXT bytes %u parts %u maximum fetched per part %u\n",total,count,peak);
}
typedef struct {unsigned calls,stop;} wheel_t;
static bool wheel(void *ctx)
{
    wheel_t *w=ctx;
    return ++w->calls==w->stop;
}
static void cancel_preview(const doc_source_t *src,doc_kind_t kind,const document_t *expected)
{
    document_t out;
    file_t *file=src->file;
    file->max_read=16384u;
    wheel_t w={0};
    doc_stop_t token={.requested=wheel,.ctx=&w};
    assert(doc_preview_until(src,kind,&out,&token)==DOC_OK);
    assert(w.calls && !token.stopped && out.cover && out.width==expected->width &&
           out.height==expected->height && !memcmp(expected->cover,out.cover,((out.width+7)/8)*out.height));
    doc_release(&out);
    /* Cover metadata, pixel decode and the last output strip. Check
     * cancellation stays latched even after the physical contact opens. */
    unsigned counts[]={1,(w.calls+3)/4,(w.calls+1)/2,(3*w.calls+3)/4,w.calls};
    for(unsigned i=0;i<sizeof counts/sizeof counts[0];i++){
        w=(wheel_t){.stop=counts[i]};token.stopped=false;
        assert(doc_preview_until(src,kind,&out,&token)!=DOC_OK);
        assert(token.stopped && w.calls==w.stop && !out.text && !out.cover && !out.cover_tone);
    }
    w=(wheel_t){0};token.stopped=false;
    assert(doc_preview_until(src,kind,&out,&token)==DOC_OK && out.cover && out.cover_tone);
    assert(out.width==expected->width && out.height==expected->height);
    assert(!memcmp(out.cover,expected->cover,((out.width+7)/8)*out.height));
    assert(!memcmp(out.cover_tone,expected->cover_tone,(out.width*out.height+1)/2));
    file->max_read=0;
    doc_release(&out);
}
static void reuse_preview(const doc_source_t *src,doc_kind_t kind)
{
    file_t *file=src->file;
    document_t a,b;
    doc_window_t w={0},hot={.skip_cover=true};
    unsigned saved=file->reads;
    file->bytes=0;
    assert(doc_window(src,kind,&w,&a)==DOC_OK && a.cover);
    uint64_t with_cover=file->bytes;
    file->bytes=0;
    assert(doc_window(src,kind,&hot,&b)==DOC_OK);
    assert(file->bytes<with_cover && !b.cover && !b.cover_tone && !b.width && !b.height);
    assert(w.identity==hot.identity && w.count==hot.count);
    assert(!strcmp(a.title,b.title) && !strcmp(a.author,b.author));
    assert(a.length==b.length && !memcmp(a.text,b.text,a.length));
    assert(a.link_count==b.link_count && a.link_cut==b.link_cut);
    for(unsigned k=0;k<a.link_count;k++){
        const doc_link_t *x=a.links+k,*y=b.links+k;
        assert(x->member==y->member && x->offset==y->offset && x->part==y->part);
        assert(!strcmp(x->label,y->label) && !strcmp(x->fragment,y->fragment));
    }
    FILE *log=fopen("reuse.tsv","a");assert(log);
    fprintf(log,"%s\t%llu\t%llu\n",doc_label(kind),(unsigned long long)with_cover,
            (unsigned long long)file->bytes);assert(!fclose(log));
    doc_release(&a);doc_release(&b);
    file->reads=saved;
}
int main(int argc,char **argv)
{
    assert(argc==3);
    if(!strcmp(argv[2],"maximum")){max_text();return 0;}
    file_t file={.f=fopen(argv[1],"rb")};
    assert(file.f && !fseek(file.f,0,SEEK_END));
    file.size=(unsigned)ftell(file.f);
    doc_source_t src={&file,file.size,part};
    if(!strncmp(argv[2],"photo",5)){
        if(argv[2][5]=='!')file.abort_at=3;
        photo_light_t image={0};
        bool got=original_read(&src,&image);
        if(got){
            assert(image.w && image.h && image.w<=960 && image.h<=1600);
            save("luma",image.pixels,image.w*image.h);
        }else assert(!image.w && !image.h && !image.pixels);
        printf("%u %u %u %u\n",(unsigned)got,image.w,image.h,file.reads);
        original_release(&image);
        assert(!image.pixels);
        fclose(file.f);
        return 0;
    }
    doc_kind_t kind=doc_format(argv[1]);
    assert(kind && *doc_label(kind));
    document_t doc;
    if(!strcmp(argv[2],"previewcost")){
        assert(doc_preview(&src,kind,&doc)==DOC_OK && doc.cover && !doc.text);
        printf("%llu %u ",(unsigned long long)file.bytes,file.reads);
        doc_release(&doc);
        file.bytes=0;file.reads=0;
        doc_window_t hot={.skip_cover=true};
        assert(doc_window(&src,kind,&hot,&doc)==DOC_OK && !doc.cover && doc.length);
        printf("%llu %u\n",(unsigned long long)file.bytes,file.reads);
        doc_release(&doc);
        assert(!fclose(file.f));return 0;
    }
    if(!strcmp(argv[2],"navigation")){
        unsigned parts=1;
        for(unsigned k=0;k<parts;k++){
            doc_window_t w={.index=k};
            assert(doc_window(&src,kind,&w,&doc)==DOC_OK);
            parts=w.count;
            assert(doc.link_count<=DOC_LINK_MAX);
            printf("%u:%u:%u:%s:%s\n",k,doc.link_count,doc.link_cut,doc.title,doc.author);
            for(unsigned i=0;i<doc.link_count;i++){
                doc_link_t *item=doc.links+i;
                assert(item->part<parts);
                const char *at="-";
                if(item->offset!=UINT32_MAX){
                    assert(item->part==k && item->offset<=doc.length);
                    at=(const char *)doc.text+item->offset; /* Headings have a private two-byte prefix. */
                    while(*at=='\n'||*at=='\r')at++;
                    if(!strncmp(at,"# ",2))at+=2;
                }
                printf("%u:%s:%s:%c\n",item->part,item->label,item->fragment,*at?*at:'?');
            }
            doc_release(&doc);
        }
        assert(!fclose(file.f));return 0;
    }
    if(!strcmp(argv[2],"windows")){
        FILE *joined=fopen("joined.bin","wb");
        assert(joined);
        unsigned max=0,identity=0,parts=0;
        for(unsigned i=0;!i || i<parts;i++){
            doc_window_t w={.index=i};
            assert(doc_window(&src,kind,&w,&doc)==DOC_OK);
            if(!i){identity=w.identity;parts=w.count;}
            assert(identity==w.identity && parts==w.count && w.index==i);
            assert(fwrite(doc.text,1,doc.length,joined)==doc.length);
            if(doc.length>max)max=doc.length;
            doc_release(&doc);
        }
        assert(parts>1 && max<=DOC_SLICE+512);
        printf("%u %u\n",parts,max);
        fclose(joined);fclose(file.f);return 0;
    }
    doc_result_t status=doc_read(&src,kind,&doc);
    printf("%d %u %u %u\n",status,doc.length,doc.width,doc.height);
    if(!status){
        assert(doc.text && doc.length && doc.length<=DOC_MAX_TEXT);
        assert(memchr(doc.text,0,doc.length)==NULL);
        assert(memchr(doc.title,0,sizeof doc.title) && memchr(doc.author,0,sizeof doc.author));
        save("text",doc.text,doc.length);
        save("title",doc.title,(unsigned)strlen(doc.title));
        save("author",doc.author,(unsigned)strlen(doc.author));
        if(doc.cover){
            assert(doc.width && doc.height && doc.width<=384 && doc.height<=400);
            save("cover",doc.cover,((doc.width+7)/8)*doc.height);
            assert(doc.cover_tone==doc.cover+((doc.width+7)/8)*doc.height);
            save("tone",doc.cover_tone,(doc.width*doc.height+1)/2);
            /* Uneven reduction, including non-byte-aligned rows and both
             * orientations of the serpentine kernel, as in the shelf. */
            for(unsigned mode=0;mode<3;mode++){
                jacket_source_t in={doc.cover,mode==2?NULL:doc.cover_tone,doc.width,doc.height,173,217};
                jacket_filter_t f;
                uint8_t thumb[217*22];
                memset(&f,0xdb,sizeof f);
                for(unsigned j=0;j<217;j++){
                    const uint8_t *p=jacket_row(&f,&in,j,mode==1);
                    assert((p[21]&7)==7);
                    memcpy(thumb+22*j,p,22);
                }
                save(mode==2?"icv":mode==1?"solid":"thumb",thumb,sizeof thumb);
            }
        }else assert(!doc.width && !doc.height);
    }else assert(!doc.text && !doc.cover);
    unsigned full_reads=file.reads;
    if(kind>=DOC_DOCX && kind<=DOC_AZW3){
        document_t preview;
        file.reads=0;
        doc_result_t p=doc_preview(&src,kind,&preview);
        assert(!preview.text && !preview.length);
        if(!status){
            assert(p==DOC_OK && doc.width==preview.width && doc.height==preview.height);
            if(doc.cover)assert(preview.cover && !memcmp(doc.cover,preview.cover,((doc.width+7)/8)*doc.height));
            if(kind!=DOC_DOCX)assert(!strcmp(doc.title,preview.title) && !strcmp(doc.author,preview.author));
            if(kind!=DOC_DOCX)assert(file.reads<full_reads);
        }
        if(!status && doc.cover)reuse_preview(&src,kind);
        if(status==DOC_LOCKED)assert(p==DOC_LOCKED && !preview.cover);
        doc_release(&preview);
        if(!p && !strcmp(argv[2],"interrupt")){
            unsigned reads=file.reads;
            if(!status && doc.cover)cancel_preview(&src,kind,&doc);
            for(unsigned at=1;at<=reads;at++){
                file.reads=0;file.abort_at=at;
                assert(doc_preview(&src,kind,&preview)!=DOC_OK);
                assert(!preview.text && !preview.cover);
            }
            file.abort_at=0;
        }
    }
    doc_release(&doc);
    if(!status && !strcmp(argv[2],"interrupt")){
        /* Removing the card mid-read must not return a partial book. */
        unsigned reads=full_reads;
        for(unsigned at=1;at<=reads;at++){
            file.reads=0;file.abort_at=at;
            assert(doc_read(&src,kind,&doc)!=DOC_OK);
            assert(!doc.text && !doc.cover);
        }
        src.size=DOC_MAX_SOURCE+1;
        assert(doc_read(&src,kind,&doc)==DOC_LIMIT);
    }
    assert(!fclose(file.f));
    return 0;
}
