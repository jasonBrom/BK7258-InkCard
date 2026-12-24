static void book_go(model_t *m,unsigned page)
{
    if(!page || page>book_total())return;
    book_turn_deferred((int)page-(int)book_page());
    m->book_save_at=m->now+1600u;
    m->view=READING;m->focus=0;
}
static void book_seek_start(model_t *m)
{
    m->view=BOOK_SEEK;m->part_pick=book_parts()>1;
    m->page_pick=m->part_pick?book_part():book_page();m->place=1;
    while(m->place<=(m->part_pick?book_parts():book_total())/10u)m->place*=10u;
}
static unsigned current_heading(void)
{
    unsigned next=book_first_section(book_page());
    if(next<book_sections() && book_section(next,NULL)==book_page())++next;
    return next;
}
static void reading_input(model_t *m,button_t key)
{
    int dir=key==KEY_PREV || key==KEY_SOUND?-1:key==KEY_NEXT || key==KEY_AUTO?1:0;
    if(key!=KEY_OK && !dir)return;
    bool held=key==KEY_SOUND || key==KEY_AUTO;
    if(m->view==BOOK_STYLE){
        if(dir){
            if(m->focus==0){
                int px=m->type_size+dir*(held?4:2);
                m->type_size=px<20?20:px>36?36:px;
            }else if(m->focus==1)m->type_space=8+4*cycle((m->type_space-8)/4,dir,3);
            else m->type_margin=16+16*cycle((m->type_margin-16)/16,dir,3);
        }else if(m->focus<2)m->focus++;
        else if(book_apply_style((book_style_t){m->type_size,m->type_space,m->type_margin})){
            m->view=READING;m->focus=0;m->book_save_at=m->now+1600u;
        }
        return;
    }
    if(m->view==BOOK_INFO){
        if(dir && book_card()->tone){
            m->cover_mode=(uint8_t)cycle(m->cover_mode,dir,m->gray_fault?2:COVER_COUNT);
            if(m->cover_mode>=COVER_PURE)m->quick_pages=0;
        }
        else if(!dir){m->view=READING;m->focus=0;}
        return;
    }
    if(m->view==BOOK_LINKS){
        unsigned n=book_links();
        if(!n){m->focus=0;m->view=BOOK_MENU;return;}
        if(!dir){
            if(book_follow(m->focus)){m->view=READING;m->focus=0;m->book_save_at=m->now+1600u;}
            else m->note=book_error()?book_error():"无法定位原书条目";
        }else if(!held)m->focus=cycle(m->focus,dir,n);
        else if(dir<0)m->focus=m->focus>BOOK_TOC_ROWS?m->focus-BOOK_TOC_ROWS:0;
        else m->focus=m->focus+BOOK_TOC_ROWS>=n?n-1:m->focus+BOOK_TOC_ROWS;
        return;
    }
    if(m->view==BOOK_LIST){
        unsigned n=book_count();
        if(!n){leave(m);return;}
        if(m->focus>=n)m->focus=0;
        if(!dir){
            if(book_select(m->focus)){m->view=READING;m->focus=0;}
            else m->note=book_error();
        }else if(!held)m->focus=cycle(m->focus,dir,n);
        else if(dir<0)m->focus=m->focus>BOOK_TOC_ROWS?m->focus-BOOK_TOC_ROWS:0;
        else m->focus=m->focus+BOOK_TOC_ROWS>=n?n-1:m->focus+BOOK_TOC_ROWS;
        return;
    }
    if(m->view==READING){
        if(!dir){m->view=BOOK_MENU;m->focus=0;return;}
        if(held && book_near_link(dir)){
            m->book_save_at=m->now+1600u;return;
        }
        if(held && book_parts()>1 && book_sections() &&
           (dir>0?book_page()==book_total():book_page()==1)){
            book_turn_deferred(dir);m->book_save_at=m->now+1600u;return;
        }
        if(held && book_sections() && !(book_partial_index() &&
            (book_page()>book_section(book_sections()-1,NULL) ||
             (dir>0 && book_page()==book_section(book_sections()-1,NULL))))){
            unsigned at=book_first_section(book_page()+(dir>0?1u:0u));
            if(dir<0)book_go(m,at?book_section(at-1,NULL):1);
            else book_go(m,at<book_sections()?book_section(at,NULL):book_total());
        }else{
            book_turn_deferred(dir*(held?10:1));m->book_save_at=m->now+1600u;
        }
        return;
    }
    if(m->view==BOOK_SEEK){
        if(!m->place){book_seek_start(m);return;}
        unsigned limit=m->part_pick?book_parts():book_total();
        if(held){m->page_pick=dir<0?1:limit;m->place=1;}
        else if(dir){
            unsigned digit=m->page_pick/m->place%10u;
            m->page_pick=m->page_pick-digit*m->place+cycle(digit,-dir,10u)*m->place;
        }else if(m->place>1u)m->place/=10u;
        else if(!m->page_pick || m->page_pick>limit){
            m->page_pick=m->part_pick?book_part():book_page();m->place=1;
            while(m->place<=limit/10u)m->place*=10u;
            m->note="页码超出范围，请重新选择";
        }else if(m->part_pick){
            if(!book_seek_part(m->page_pick)){m->note=book_error();return;}
            m->part_pick=false;m->page_pick=book_page();m->place=1;
            while(m->place<=book_total()/10u)m->place*=10u;
            m->book_save_at=m->now+1600u;
        }else book_go(m,m->page_pick);
        return;
    }
    if(m->view==BOOK_CONTENTS){
        unsigned n=book_sections();
        if(!dir){
            if(!m->focus)book_seek_start(m);
            else book_go(m,book_section(m->focus-1,NULL));
        }else if(!held)m->focus=cycle(m->focus,dir,n+1);
        else if(dir<0)m->focus=m->focus>BOOK_TOC_ROWS?m->focus-BOOK_TOC_ROWS:0u;
        else m->focus=m->focus+BOOK_TOC_ROWS>n?n:m->focus+BOOK_TOC_ROWS;
        return;
    }
    unsigned extra=book_sections()?1u:0u,native=book_links()?1u:0u;
    if(dir){m->focus=cycle(m->focus,dir,7u+extra+native);return;}
    if(native && m->focus==3){
        m->view=BOOK_LINKS;m->focus=book_link_focus();return;
    }
    unsigned id=m->focus>=3?m->focus-native+!extra:m->focus;
    switch(id){
    case 0:{
        book_style_t style=book_style();
        m->type_size=style.size;m->type_space=style.space;m->type_margin=style.margin;
        m->focus=0;m->view=BOOK_STYLE;break;
    }
    case 1:m->note=book_mark()?"书签已保存":"无法写入书签";break;
    case 2:if(book_jump_deferred()){m->view=READING;m->book_save_at=m->now+1600u;}else m->note="暂无可用书签";break;
    case 3:
        m->view=BOOK_CONTENTS;m->focus=current_heading();break;
    case 4:book_seek_start(m);break;
    case 5:
        if(m->quick_pages){m->quick_pages=0;m->view=READING;}
        else{m->view=SPEED_PROMPT;m->quick_profile=QUICK_BALANCED;}
        break;
    case 7:m->view=BOOK_INFO;m->focus=0;break;
    default:
        if(book_count()>1){book_close();m->focus=book_choice();m->view=BOOK_LIST;}
        else leave(m);
        break;
    }
}
