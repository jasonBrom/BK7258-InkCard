/* Fixed-file fixtures. Full archive tests use book_storage.c + the real
 * decoder rather than this module. */
#include "book_storage.h"
#include <string.h>
#include <stdlib.h>
unsigned fixture_books;
bool storage_books(book_item_t *list,unsigned *count,unsigned limit)
{
    static const char *const names[]={
        "雾中的城","城市的另一面","山间漫步","灯火与远方","夜航","雨天再读",
        "白色小镇的最后一个夏天与刚刚走到尽头的小路","林间笔记"};
    for(unsigned i=0;i<fixture_books && i<8 && *count<limit;i++){
        book_item_t *item=list+(*count)++;
        *item=(book_item_t){.size=2024u+i*412381u,.kind=i%2?DOC_EPUB:DOC_AZW3,.path="BOOKS/BOOK~1.EPU"};
        strcpy(item->title,names[i]);
        item->path[11]=(char)('1'+i);
    }
    return true;
}
doc_result_t storage_document(const book_item_t *item,document_t *out)
{
    if(!fixture_books)return DOC_IO;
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
void doc_release(document_t *doc){free(doc->text);free(doc->cover);}
