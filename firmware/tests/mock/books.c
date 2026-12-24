/* Fixed-file fixtures. Full archive tests use book_storage.c + the real
 * decoder rather than this module. */
#include "book_storage.h"
#include "photo_files.h"
#include <string.h>
#include <stdlib.h>
#include <assert.h>
#ifdef INK_STORY_FRAMES
#include <stdio.h>
/* Built only by story_frames.py, in its private extraction directory. */
static void extracted(const char *path,void *data,size_t n)
{
    FILE *file=fopen(path,"rb");
    assert(file && fread(data,1,n,file)==n && fgetc(file)==EOF);
    fclose(file);
}
static doc_result_t from_story(document_t *out,bool body)
{
    out->width=264;out->height=400;out->cover=malloc(13200+52800);
    assert(out->cover);
    extracted("cover",out->cover,13200);
    out->cover_tone=out->cover+13200;
    extracted("tone",out->cover+13200,52800);
    strcpy(out->title,"雾线以北");strcpy(out->author,"山岚手记");
    if(body){
        out->length=INK_STORY_SIZE;out->text=malloc(out->length+1);assert(out->text);
        extracted("text",out->text,out->length);out->text[out->length]=0;
    }
    return DOC_OK;
}
#endif
unsigned fixture_books,fixture_windows,fixture_links;
unsigned originals_scan(uint8_t *ids,unsigned cap){(void)ids;(void)cap;return 0;}
const char *original_name(unsigned id){(void)id;return "夏日的尽头，走过一条漫长的山路去看晚霞";}
bool original_load(unsigned id,photo_light_t *out)
{
    if(id<100 || id>102)return false;
    unsigned w=out->w=id==100?315:id==101?209:1;
    unsigned h=out->h=id==100?201:id==101?458:64;
    out->pixels=malloc(w*h);
    if(!out->pixels)return false;
    for(unsigned j=0;j<h;j++)for(unsigned i=0;i<w;i++)
        out->pixels[j*w+i]=(uint8_t)((i+j)*200/(w+h));
    return true;
}
void original_release(photo_light_t *out){free(out->pixels);}
bool storage_books(book_item_t *list,unsigned *count,unsigned limit)
{
    static const char *const names[]={
        "雾中的城","城市的另一面","山间漫步","灯火与远方","夜航","雨天再读",
        "白色小镇的最后一个夏天与刚刚走到尽头的小路","林间笔记"};
    for(unsigned i=0;i<fixture_books && i<8 && *count<limit;i++){
        book_item_t *item=list+(*count)++;
        *item=(book_item_t){.size=2024u+i*412381u,.kind=i%2?DOC_EPUB:DOC_AZW3,.path="BOOKS/BOOK~1.EPU"};
        strcpy(item->title,names[i]);
#ifdef INK_STORY_FRAMES
        if(i==1)item->size=INK_STORY_FILE;
#endif
        item->path[11]=(char)('1'+i);
    }
    return true;
}
unsigned preview_reads,skip_requests;
bool mock_preview_io,mock_body_io;
uint32_t *mock_body_swap;
doc_result_t storage_preview(const book_item_t *item,document_t *out)
{
    ++preview_reads;
    if(mock_preview_io)return DOC_IO;
#ifdef INK_STORY_FRAMES
    if(item->path[11]=='2')return from_story(out,false);
#endif
    strcpy(out->title,item->title);
    strcpy(out->author,"山岚实验室");
    unsigned id=(unsigned)(item->path[11]-'0');
    if(id==4)return DOC_OK;
    unsigned w=out->width=id%3==1?384:231,h=out->height=id%3==1?216:364;
    unsigned pitch=(w+7)/8;
    out->cover=malloc(h*pitch);
    if(!out->cover)return DOC_NOMEM;
    memset(out->cover,255,pitch*h);
    for(unsigned j=0;j<h;j++)for(unsigned k=0;k<w;k++){
        int dx=(int)k-(int)w/2,dy=(int)j-(int)h/3;
        if((k<10 || j+22>h || (j>h/2+(unsigned)abs(dx-37)*2/3 && ((j+k)/7)%2) ||
            dx*dx+dy*dy<2700) != (id%3==0))
            out->cover[j*pitch+k/8]&=~(128u>>(k%8));
    }
    return DOC_OK;
}
doc_result_t storage_preview_until(const book_item_t *item,document_t *out,doc_stop_t *stop)
{
    if(doc_stopped(stop))return DOC_IO;
    doc_result_t result=storage_preview(item,out);
    /* Model a key while a decoded cover is still private to this pass. */
    (void)doc_stopped(stop);
    return result;
}
doc_result_t storage_window(const book_item_t *item,doc_window_t *window,document_t *out)
{
    if(window->skip_cover)skip_requests++;
    if(mock_body_io)return DOC_IO;
    if(mock_body_swap)++*mock_body_swap;
    if(fixture_windows){
        window->identity=8723;
        window->count=fixture_windows;
        if(window->index>=window->count)return DOC_IO;
        out->length=3000;
        out->text=malloc(out->length+1);
        memset(out->text,'A'+window->index,out->length);out->text[out->length]=0;
        if(fixture_links){
            memcpy(out->text,"# A\n",4);
            const char *names[]={"山路","林中小屋","断开的锚点","夜航","归途"};
            unsigned parts[]={0,0,1,1,2};
            unsigned pos[]={0,1400,2999,0,0};
            out->text[2999]='\n';
            out->link_count=5;out->links=calloc(5,sizeof(doc_link_t));assert(out->links);
            for(unsigned i=0;i<5;i++){
                doc_link_t *v=out->links+i;
                v->member=parts[i]+1u;v->part=(uint16_t)parts[i];
                v->offset=parts[i]==window->index?pos[i]:UINT32_MAX;
                v->fragment[0]=(char)('a'+i);
                strcpy(v->label,names[i]);
            }
        }
        return DOC_OK;
    }
    window->count=1;
    return storage_document(item,out);
}
doc_result_t storage_document(const book_item_t *item,document_t *out)
{
    if(!fixture_books)return DOC_IO;
#ifdef INK_STORY_FRAMES
    if(item->path[11]=='2')return from_story(out,true);
#endif
    const char *body="# 清晨\n山路上有几片落叶。\n# 下午\n天色渐暗。";
    out->text=malloc(strlen(body)+1);
    if(!out->text)return DOC_NOMEM;
    strcpy((char *)out->text,body);
    out->length=(unsigned)strlen(body);
    strcpy(out->title,item->title);
    return DOC_OK;
}
bool storage_same_book(const book_item_t *item){(void)item;return true;}
const char *doc_label(doc_kind_t kind){return kind==DOC_AZW3?"AZW3":kind==DOC_EPUB?"EPUB":"TXT";}
const char *doc_message(doc_result_t r){(void)r;return "书籍读取失败";}
void doc_release(document_t *doc){free(doc->text);free(doc->cover);free(doc->links);}
