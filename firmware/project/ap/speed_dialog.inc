static void speed_dialog(void)
{
    header("实验速刷");
    bool chat=s->speed_from_options && s->focus==DISPLAY_CHAT;
    center(153,chat?"小智速显":s->page==BOOK_PAGE?"阅读速刷":"翻页速刷",38);
    {
        center(214,s->quick_profile==QUICK_LIGHT?"轻快  /  小幅变化提速":
            s->quick_profile==QUICK_DEEP?"浓墨  /  大幅变化用原厂":"均衡  /  翻页加深笔画",24);
        center(261,"上下换档  ·  最多 90 秒或 40 次",24);
    }
    rule(296);
    center(360,"使用非原厂波形",28);
    center(419,"可能产生残影或损伤屏幕",24);
    center(472,"请在常温下短时体验",23);
    center(533,chat?(s->bridge || (voice_options()&ASSIST_PRESS)?"确认后进入小智助手页":"进入助手页将允许语音唤醒"):"残影较多时停下自动清屏",23);
    rule(592);
    center(654,s->note?s->note:"确认接受风险后按中键",24);
    hints(s->note?"接通供电后再确认":"中键 同意并开始","长按取消");
}
