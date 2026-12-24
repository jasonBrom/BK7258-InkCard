#pragma once
#include "reader/document.h"

enum { BOOK_COUNT_LIMIT=128, BOOK_ITEM_TITLE=120 };
typedef struct {
    char path[20];       /* FAT alias from the directory, never from the book. */
    char title[BOOK_ITEM_TITLE+1];
    unsigned size;
    uint32_t modified;
    doc_kind_t kind;
} book_item_t;

/* All functions run in a storage_read_begin / storage_read_end group. */
bool storage_books(book_item_t *list,unsigned *count,unsigned limit);
doc_result_t storage_preview_until(const book_item_t *item,document_t *out,doc_stop_t *stop);
doc_result_t storage_preview(const book_item_t *item,document_t *out);
doc_result_t storage_window(const book_item_t *item,doc_window_t *window,document_t *out);
doc_result_t storage_document(const book_item_t *item,document_t *out);
bool storage_same_book(const book_item_t *item);
