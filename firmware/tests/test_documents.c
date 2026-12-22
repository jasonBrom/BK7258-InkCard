/* Run the production codecs with bounded, random-access input. The Python
 * driver generates all the books in its own temporary directory. */
#include "reader/document.h"
#include "photo_files.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
typedef struct {FILE *f;unsigned size,reads,abort_at;} file_t;

static bool part(void *handle,uint32_t at,void *dst,unsigned n){
    file_t *src=handle;
    assert(at<=src->size && n<=src->size-at);
    if(++src->reads==src->abort_at)return false;
    return fseek(src->f,at,SEEK_SET)==0 && fread(dst,1,n,src->f)==n;
}
static void save(const char *name,const void *data,unsigned n)
{
    FILE *file=fopen(name,"wb");
    assert(file && fwrite(data,1,n,file)==n && fclose(file)==0);
}
int main(int argc,char **argv)
{
    assert(argc==3);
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
        if(status==DOC_LOCKED)assert(p==DOC_LOCKED && !preview.cover);
        doc_release(&preview);
        if(!p && !strcmp(argv[2],"interrupt")){
            unsigned reads=file.reads;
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
