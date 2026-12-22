/* Return 0 control only, 1 text, 2 binary, -1 error. Handle fragmented messages and pings. */
static int xws_read(xclient_t*c,unsigned*size,unsigned ms){
    unsigned used=0,type=0;uint32_t start=rtos_get_time();
    while(xalive() && rtos_get_time()-start<ms){
        uint8_t b[8];if(!xread(&c->t,b,2,ms))break;
        unsigned op=b[0]&15,n=b[1]&127;bool fin=b[0]&128;
        if((b[0]&112)||(b[1]&128)||op==8||(op>2&&op<8)||op>10)break;
        if(op>=9){
            unsigned char ctrl[125];
            if(n>125||!fin||!xread(&c->t,ctrl,n,ms))break;
            if(op==9&&!xws_send(c,10,ctrl,n))break;
            if(!type)return 0; /* Control-only, no fragmented message in flight. */
            continue;
        }
        if(n==127)break;
        if(n==126){if(!xread(&c->t,b,2,ms))break;n=xbe16(b);if(n<126)break;}
        if((op==0)==(type==0)||n>X_CAP-used)break;
        if(op)type=op;
        if(!xread(&c->t,c->buf+used,n,ms))break;
        used+=n;
        if(fin){
            c->buf[used]=0;*size=used;
            return type;
        }
    }
    xfail(23);return -1;
}
static int xmq_read(xclient_t*c,unsigned *size,unsigned ms){
    unsigned char b=0;uint32_t start=rtos_get_time();
    while(xalive() && rtos_get_time()-start<ms){
        if(!xread(&c->t,&b,1,ms))break;
        unsigned h=b,n=0,m=1;
        do{
            if(m>2097152||!xread(&c->t,&b,1,ms))return -1;
            n+=(b&127)*m;m*=128;
        }while(b&128);
        if(n>X_CAP||!xread(&c->t,c->buf,n,ms))break;
        if(h==0x20)return n==2&&c->buf[1]==0?3:-1;
        if((h>>4)==13)return n?-1:0;
        if((h>>4)!=3||n<2)break;
        unsigned pos=2+xbe16((const unsigned char*)c->buf);
        if(h&4)break;
        if(h&2){
            if(pos+2>n)break;
            unsigned char ack[]={0x40,2,c->buf[pos],c->buf[pos+1]};
            if(!xsend(&c->t,ack,4))break;
            pos+=2;
        }
        if(pos>=n)break;
        memmove(c->buf,c->buf+pos,n-pos);*size=n-pos;c->buf[*size]=0;
        return 1;
    }
    xfail(24);return -1;
}
