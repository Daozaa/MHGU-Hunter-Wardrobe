#ifdef _WIN32
// The release's CJK subset omits characters used by outfit and folder
// names. Rasterize the visible labels with the system font into one small
// transparent texture, leaving all input and focus to Relink's real widgets.
// No global font replacement or extra RomFS overlay is needed.
typedef struct { char text[800]; int y,h; U rgb; } Caption;
static Caption caption[48];
static int caption_count,offset_y,font_px,pad_px,ui_width,ui_height,text_handle,ink_height;
static U text_hash;
static bool have_font;
static HFONT face;
static void text_begin(void){
    float h=rm.ui_content_h(api),scale=legacy_scale();
    font_px=(int)(12*scale+.5f);
    pad_px=(int)(6*scale+.001f);
    ui_width=(int)(rm.ui_content_w(api));
    ui_height=(int)h;
    caption_count=0;offset_y=0;
    if(ui_width<180 || ui_width>2048 || font_px<10 || font_px>64){have_font=false;return;}
    static int previous;
    if(previous!=font_px){
        if(face)DeleteObject(face);
        face=CreateFontW(-font_px-1,0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
                         OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,ANTIALIASED_QUALITY,
                         DEFAULT_PITCH,L"Microsoft YaHei UI");
        previous=font_px;
    }
    have_font=face!=NULL;
}
static void advance_control(void){offset_y+=font_px+3*pad_px;}
static void text_release(void){
    if(text_handle)rm.ui_texture_destroy(text_handle);
    text_handle=0;text_hash=0;
}
static bool queue_text(const char *s,int h,U rgb){
    if(!have_font || caption_count>=48)return false;
    Caption *c=caption+caption_count++;
    short_name(c->text,s,sizeof c->text-1);
    c->y=offset_y;c->h=h;c->rgb=rgb;
    return true;
}
static bool draw_text_layer(int height){
    HDC dc=CreateCompatibleDC(NULL);
    if(!dc)return false;
    BITMAPINFO bitmap={.bmiHeader={sizeof(BITMAPINFOHEADER),ui_width,-height,1,32,BI_RGB}};
    U *pixels=NULL;
    HBITMAP surface=CreateDIBSection(dc,&bitmap,DIB_RGB_COLORS,(void**)&pixels,NULL,0);
    if(!surface){DeleteDC(dc);return false;}
    HGDIOBJ old=SelectObject(dc,surface),oldface=SelectObject(dc,face);
    memset(pixels,0,(size_t)ui_width*height*4);
    SetTextColor(dc,RGB(255,255,255));SetBkMode(dc,TRANSPARENT);
    for(int j=0;j<caption_count;j++){
        Caption *c=caption+j;
        RECT bounds={pad_px,c->y,ui_width-4*pad_px,c->y+c->h};
        wchar_t *wide_label=wide(c->text,CP_UTF8);
        if(!wide_label)continue;
        DrawTextW(dc,wide_label,-1,&bounds,DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS|DT_NOPREFIX);
        free(wide_label);
    }
    GdiFlush();
    for(int j=0;j<caption_count;j++){
        Caption *c=caption+j;
        for(int k=c->y*ui_width;k<(c->y+c->h)*ui_width && k<height*ui_width;k++)
            pixels[k]=c->rgb|((pixels[k]&255)<<24);
    }
    int id=rm.ui_texture_raw(api,pixels,ui_width,height);
    SelectObject(dc,oldface);SelectObject(dc,old);
    DeleteObject(surface);DeleteDC(dc);
    if(!id)return false;
    text_release();text_handle=id;ink_height=height;
    return true;
}
static void text_end(void){
    if(!have_font || !caption_count)return;
    U hash=(U)ui_width*131u+font_px;
    for(int i=0;i<caption_count;i++){
        const Caption *c=caption+i;
        hash=(hash^crc(c->text)^c->rgb^c->y^(c->h<<16))*16777619u;
    }
    if(text_hash!=hash || !text_handle){
        int h=offset_y>2048?2048:offset_y;
        if(!draw_text_layer(h)){
            for(int i=0;i<caption_count;i++)
                rm.ui_text_at(pad_px,caption[i].y+(caption[i].h-font_px)/2,caption[i].text,0xffffffff);
            return;
        }
        text_hash=hash;
    }
    rm.ui_image_at(text_handle,0,0,ui_width,ink_height);
}
static void text_shutdown(void){
    text_release();
    if(face){DeleteObject(face);face=NULL;}
}
#else
// Mobile uses Relink's ImGui font. The window can scroll long lists.
static int offset_y,font_px,pad_px;
static void text_begin(void){offset_y=0;}
static void advance_control(void){}
static void text_release(void){}
static bool queue_text(const char *label,int height,U rgb){
    (void)label;(void)height;(void)rgb;
    return false;
}
static void text_end(void){}
static void text_shutdown(void){}
#endif
