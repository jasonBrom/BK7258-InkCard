/* A single thread owns TLS at any given time. During local utterance
 * capture the connector can finish metadata discovery without waiting
 * for audio. An old or unrequested tool call cannot read the device. */
static int xpreflight(xclient_t *c,unsigned timeout)
{
    if(c->answer_window)return -1;
    int ready=xtcp_pending(c,timeout);
    if(ready<=0)return ready;
    unsigned length=0;
    int type=xreceive(c,&length,2500);
    if(type<0)return -1;
    if(type!=1)return type?1:0;
    cJSON *root=cJSON_Parse(c->buf);
    const char *kind=xstr(root,"type"),*sid=xstr(root,"session_id");
    bool ok=true;
    if(!sid || xsame(sid,c->sid)){
        if(xsame(kind,"mcp"))ok=xmcp(c,root);
        if(xsame(kind,"error") || xsame(kind,"goodbye"))ok=false;
    }
    cJSON_Delete(root);
    return ok?1:-1;
}
static bool xpreflight_flush(xclient_t *c)
{
    for(int i=0;i<6;i++){
        int v=xpreflight(c,0);
        if(!v)break;
        if(v<0)return xfail(39);
    }
    return true;
}
