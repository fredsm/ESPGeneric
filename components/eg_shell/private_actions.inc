#include "private_io.inc"
static const char *private_error(int rc){
    switch(rc){
    case EG_OK:return "Saved";
    case EG_AUTH:return "Access denied";
    case EG_MISSING:return "No backup";
    case EG_BUSY:return "Wait and retry";
    case EG_FULL:return "Store full";
    case EG_INVALID:return "Check input";
    case EG_DENIED:return "Locked";
    default:return "Storage unavailable";
    }
}
static char *private_target(unsigned field,unsigned *n){
#define TARGET(f) do{*n=sizeof(priv.draft.f)-1;return priv.draft.f;}while(0)
    switch(field){
    case FIELD_NAME:TARGET(name);
    case FIELD_VALUE:TARGET(value);
    case FIELD_NOTE:TARGET(note);
    case FIELD_USER:TARGET(user);
    case FIELD_ORIGIN:TARGET(origin);
    case FIELD_CATEGORY:TARGET(category);
    case FIELD_EXPIRY:TARGET(expiry);
    case SEARCH_BOOK:*n=40;return priv.search;
    default:*n=priv.book?64:12;return NULL;
    }
#undef TARGET
}
static void private_input(eg_shell_t *s,unsigned field){
    if(priv.field || s->router->modal)return;
    unsigned n=0;
    char *target=private_target(field,&n);
    eg_keyboard_layout_request_t layout={.viewport={.width=s->w,.height=s->h},.font_width=6,.font_height=8,.min_key_height=s->h<100?13:0,.input_methods=EG_KEYBOARD_TOUCH};
    eg_keyboard_request_t req={.workspace=priv.work,.destination=priv.input,.workspace_capacity=sizeof priv.work,
        .destination_capacity=sizeof priv.input,.maximum=n,.sensitive=true,
        .initial_mode=!target && !priv.book?EG_KEYBOARD_MODE_DIGITS_ONLY:0};
    if(eg_keyboard_render_open(s->keys,s->modal,s->keyboard,s->router,&req,&layout)){
        MAN(s)->message="Keyboard unavailable";return;
    }
    eg_book_t *b=&eg_lock.book[priv.book];
    priv.epoch=eg_lock.epoch;priv.revision=b->revision;
    priv.record=b->open && priv.index<b->count?b->rows[priv.index].id:0;
    priv.reveal=0;
    priv.field=field;s->naming=true;priv.deadline=s->now+60000000;
}
static void private_edit(void){
    eg_book_t *b=eg_lock.book+priv.book;
    priv.fresh=priv.index>=b->count;
    priv.draft=priv.index<b->count?b->rows[priv.index]:(eg_record_t){.kind=priv.book?0:1};
    priv.screen=PRIV_FORM;priv.reveal=0;
}
static void private_result(eg_shell_t *s){
    unsigned field=priv.field,n=0;
    s->naming=false;
    int rc=EG_OK;
    char *target=private_target(field,&n);
    bool ok=priv.waiting || s->modal->result==EG_KEYBOARD_MODAL_CONFIRMED;
    if(priv.waiting){
        if(!eg_auth_poll(s->now,&rc))return;
        priv.waiting=false;priv.field=0;s->dirty=ALL_CELLS;
        goto completed;
    }
    priv.field=0;s->dirty=ALL_CELLS;
    if(!ok)goto done;
    if(priv.epoch!=eg_lock.epoch){rc=EG_DENIED;goto done;}
    if(target){
        eg_wipe(target,n+1);memcpy(target,priv.input,strlen(priv.input));
        if(field==SEARCH_BOOK)priv.index=0;
    }else if(field==KEY_OLD || field==KEY_NEW){
        strcpy(field==KEY_OLD?priv.old:priv.first,priv.input);
        eg_wipe(priv.input,sizeof priv.input);
        private_input(s,field==KEY_OLD?KEY_NEW:KEY_CONFIRM);
        if(priv.field)return;
        rc=EG_BUSY;
    }else{
        if(field==KEY_CONFIRM && strcmp(priv.first,priv.input)){rc=EG_INVALID;goto done;}
        unsigned action=field==RESTORE_BOOK?EG_RESTORE:field!=KEY_CONFIRM?EG_OPEN:
                        priv.changing?EG_ROTATE:EG_CREATE;
        rc=eg_auth_start(priv.book,action,action==EG_ROTATE?priv.old:priv.input,priv.input,s->now);
        if(rc)goto done;
        eg_wipe(priv.input,sizeof priv.input);eg_wipe(priv.work,sizeof priv.work);
        eg_wipe(priv.first,sizeof priv.first);eg_wipe(priv.old,sizeof priv.old);
        priv.waiting=true;priv.field=field;
        MAN(s)->message="Checking...";changed(s);return;
completed:
        if(field==KEY_CONFIRM && !rc && priv.tool==PRIV_PREFS)eg_lock_close(0);
        if(!rc){
            eg_book_t *b=&eg_lock.book[priv.book];
            if((field==APPROVE_VIEW || field==APPROVE_EDIT || field==APPROVE_DELETE ||
                field==APPROVE_EXPORT || field==APPROVE_BACKUP) &&
               (priv.revision!=b->revision || (field!=APPROVE_BACKUP &&
                (priv.index>=b->count || b->rows[priv.index].id!=priv.record)))){
                eg_lock_close(priv.book);private_list(s);rc=EG_DENIED;goto done;
            }
            if(field==UNLOCK_DEVICE){
                eg_lock_close(0);s->locked=false;s->last_input=s->now;
                eg_wipe(&priv,sizeof priv);changed(s);return;
            }else if(field==APPROVE_VIEW)priv.screen=PRIV_DETAIL;
            else if(field==APPROVE_EDIT)private_edit();
            else if(field==APPROVE_DELETE){rc=eg_record_delete(priv.book,priv.index);if(!rc)private_list(s);}
            else if(field==APPROVE_BACKUP)rc=eg_book_backup(priv.book);
            else if(field==APPROVE_EXPORT && priv.index<eg_lock.book[1].count){
                eg_record_t *r=&eg_lock.book[1].rows[priv.index];
                size_t n=r->reserved[0]+256u*r->reserved[1];
                rc=r->kind!=6 || n>sizeof r->preview?EG_INVALID:
                    private_transfer(0,"User/vault-out.bin",true,r->preview,&n);
            }
        }
    }
done:
    eg_wipe(priv.work,sizeof priv.work);eg_wipe(priv.input,sizeof priv.input);
    eg_wipe(priv.first,sizeof priv.first);eg_wipe(priv.old,sizeof priv.old);
    priv.changing=false;priv.deadline=s->now+300000000;
    MAN(s)->message=rc?private_error(rc):field==APPROVE_BACKUP && ok?"Backup saved":NULL;
    s->page=0;changed(s);
}
#ifdef EG_WALLET
#include "private_import.inc"
#endif
#if defined(EG_VAULT) && !defined(ESP_PLATFORM)
/* No I/O. Exercise only the named synthetic target for each consumer. */
static bool mock_enabled(unsigned tool){return tool==EG_WIFI || tool==EG_MAPS || tool==EG_ADDON || tool==EG_PANEL;}
static bool mock_use(const char *user,const char *value){(void)user;return *value!=0;}
#endif
static void private_action(eg_shell_t *s,unsigned a,bool confirmed){
    eg_book_t *b=&eg_lock.book[priv.book];
    int rc=0;
    if(a==LOCK_NOW){private_gate(s);return;}
    if(a==SEAL){eg_lock_close(priv.book);private_list(s);changed(s);return;}
    if(a==NEW_PIN || a==NEW_SECRET || a==CHANGE_KEY){
        priv.changing=a==CHANGE_KEY;
        private_input(s,priv.changing?KEY_OLD:KEY_NEW);return;
    }
    if(a==MEDIA_BACKUP){priv.sd_backup=!priv.sd_backup;changed(s);return;}
    if(a==AUTH || a==RESTORE_BOOK){private_input(s,a);return;}
    if(!b->open)return;
    if((a==REMOVE_ROW || a==BACKUP_BOOK || a==FILE_EXPORT) && !confirmed){MAN(s)->confirm=a;changed(s);return;}
    eg_record_t *r=priv.index<b->count?b->rows+priv.index:NULL;
    switch(a){
    case BACKUP_BOOK:private_input(s,APPROVE_BACKUP);return;
    case ADD_ROW:priv.index=b->count;private_edit();break;
    case REORDER:
        if(priv.book || !r || priv.screen!=PRIV_DETAIL)return;
        rc=eg_card_first(priv.index);
        if(!rc){priv.index=0;private_list(s);}
        break;
    case SELECT_NEXT:priv.index=private_match(b,priv.index+1);break;
    case SEARCH_BOOK:if(*priv.search)eg_wipe(priv.search,sizeof priv.search);else private_input(s,a);break;
    case FILTER_FAV:priv.favorites=!priv.favorites;priv.index=0;break;
    case OPEN_ROW:case EDIT_ROW:case REMOVE_ROW:
        if(!r)return;
        if(!priv.book && r->private_card){
            private_input(s,a==OPEN_ROW?APPROVE_VIEW:a==EDIT_ROW?APPROVE_EDIT:APPROVE_DELETE);return;
        }
        if(a==OPEN_ROW)priv.screen=PRIV_DETAIL;
        else if(a==EDIT_ROW)private_edit();
        else{rc=eg_record_delete(priv.book,priv.index);if(!rc)private_list(s);}
        break;
    case FIELD_NAME:case FIELD_VALUE:case FIELD_NOTE:case FIELD_USER:case FIELD_ORIGIN:
    case FIELD_EXPIRY:case FIELD_CATEGORY:private_input(s,a);return;
    case FILE_LOAD:{
        size_t n=sizeof priv.draft.preview;
        eg_wipe(priv.draft.preview,n);
        rc=private_transfer(0,"User/vault-in.bin",false,priv.draft.preview,&n);
        if(rc)n=0;
        priv.draft.reserved[0]=n%256;priv.draft.reserved[1]=n/256;
        if(!rc)MAN(s)->message="Source retained";
        break;}
    case FILE_EXPORT:private_input(s,APPROVE_EXPORT);return;
    case FIELD_KIND:
        if(priv.book){
            if(!priv.fresh && priv.draft.kind==7){rc=EG_DENIED;break;}
            eg_wipe(priv.draft.preview,sizeof priv.draft.preview);
            eg_wipe(priv.draft.reserved,sizeof priv.draft.reserved);
        }
        priv.draft.kind=(priv.draft.kind+1)%(priv.book?8:14);priv.draft.grant=0;break;
    case FIELD_GRANT:priv.draft.grant=priv.draft.grant==8?0:priv.draft.grant?priv.draft.grant*2:1;break;
    case FIELD_PRIVATE:priv.draft.private_card^=1;break;
    case FIELD_FAV:priv.draft.favorite^=1;break;
    case FIELD_ENCODING:priv.draft.encoding^=1;break;
    case FIELD_COLOR:priv.draft.color^=1;break;
    case SHOW_VALUE:priv.offset=0;priv.reveal=priv.reveal?0:s->now+10000000;break;
    case REVEAL_NEXT:if(r && priv.reveal)priv.offset=priv.offset+18<strlen(r->value) ||
        priv.offset+18<strlen(r->user) || priv.offset+18<strlen(r->note)?priv.offset+18:0;break;
    case SAVE_ROW:
        if(priv.book && priv.draft.kind==6 && !priv.draft.reserved[0] && !priv.draft.reserved[1])rc=EG_INVALID;
        else if(priv.draft.grant && !*priv.draft.origin)rc=EG_INVALID;
        else rc=eg_record_save(priv.book,priv.index,&priv.draft);
        if(!rc){private_list(s);MAN(s)->message="Saved";}
        break;
#ifdef EG_VAULT
#ifndef ESP_PLATFORM
    case TRY_GRANT:{
        if(!r || !priv.book)return;
        const char *origin=r->grant==EG_WIFI?"demo":r->grant==EG_MAPS?"maps":
            r->grant==EG_ADDON?"addons":"panel";
        eg_use_t test={r->id,eg_lock.epoch,r->grant,origin,mock_enabled,mock_use};
        MAN(s)->message=eg_vault_use(&test)?"Mock allowed":"Mock denied";
        break;}
#endif
    case PERMIT:eg_permit();private_list(s);break;
#endif
#ifdef EG_WALLET
    case IMPORT_SD:priv.volume^=1;break;
    case IMPORT_BOOK:rc=private_import(s);if(rc==EG_MISSING){MAN(s)->message="Need User/catima.csv";rc=0;}break;
    case IMPORT_ACCEPT:if(priv.pending && priv.incoming)priv.applying=true;break;
    case PHOTO_FRONT:case PHOTO_BACK:case SCAN_CODE:
        if(r && !s->services->pressure &&
           (a!=SCAN_CODE || eg_private_limit(0)/2>=4096+strlen(r->value)*32) &&
           (a==SCAN_CODE?eg_wallet_encode(&symbol,r,s->w,s->h):
            private_photo(r,a==PHOTO_BACK,s->w,s->h))){
            priv.brightness=s->services->value[SH_LIGHT];
            private_light(s,100);
            priv.screen=PRIV_SCAN;priv.deadline=s->now+30000000;
        }else MAN(s)->message="Invalid or too dense";
        break;
    case CLOSE_CODE:private_code_end(s);break;
#endif
    default:return;
    }
    if(rc)MAN(s)->message=private_error(rc);
    s->page=0;s->dirty=ALL_CELLS;changed(s);
}
static void private_tick(eg_shell_t *s){
    if(eg_lock.permitted && (s->services->pressure || !inspect_allowed(s,EG_REF_VAULT)))eg_lock_close(1);
    if(priv.field && (s->now>=priv.deadline || (!eg_lock.locked && (s->services->pressure ||
        (priv.tool && !inspect_allowed(s,priv.book?EG_REF_VAULT:EG_REF_WALLET)))))){
        private_reset(s,true);eg_shell_home(s);return;
    }
    if(priv.field && !s->router->modal){private_result(s);return;}
    if(eg_lock.locked){
        return;
    }
    if(!private_view(s))return;
    bool disabled=priv.tool && !inspect_allowed(s,priv.book?EG_REF_VAULT:EG_REF_WALLET);
    if(priv.screen==PRIV_SCAN && (s->services->pressure || s->now>=priv.deadline)){
        private_list(s);priv.deadline=s->now+60000000;changed(s);
    }else if(disabled || s->now>=priv.deadline || s->services->pressure){
        private_reset(s,false);eg_shell_home(s);
#ifdef EG_WALLET
    }else if(priv.screen==PRIV_IMPORT){private_step(s);
#endif
    }else if(priv.reveal && s->now>=priv.reveal){priv.reveal=0;s->dirty=ALL_CELLS;changed(s);}
}
#ifdef EG_WALLET
static esp_err_t private_packet(eg_shell_t *s,eg_display_t *d,uint8_t *buf,size_t bytes){
    unsigned f=d->provider->info.format;
    unsigned bpp=f==EG_DISPLAY_RGB565?2:f==EG_DISPLAY_MONO1?1:3;
    unsigned width=s->w-s->x;if(width>bytes/bpp)width=bytes/bpp;
    if(!width || !symbol.bits)return ESP_ERR_INVALID_STATE;
    unsigned scale=symbol.scale;
    unsigned x0=(s->w-symbol.width*scale)/2;
    unsigned h=symbol.height==1?s->h*2/3:symbol.height*scale;
    unsigned y0=(s->h-h)/2;
    size_t len=bpp==1?(width+7)/8:width*bpp;
    memset(buf,255,len);
    if(s->y>=y0 && s->y<y0+h){
        unsigned y=symbol.height==1?0:(s->y-y0)/scale;
        for(unsigned i=0;i<width;i++){
            unsigned x=(s->x+i-x0)/scale;if(x>=symbol.width)continue;
            unsigned j=y*symbol.width+x;
            if(symbol.bits[j/8]&(1u<<(j%8))){
                if(bpp==1)buf[i/8]&=~(128u>>(i%8));
                else memset(buf+i*bpp,0,bpp);
            }
        }
    }
    eg_display_region_t part={s->x,s->y,width,1};
    esp_err_t e=eg_display_write(d,&part,buf,len);
    if(!e){s->x+=width;if(s->x==s->w){s->x=0;s->y++;}}
    return e;
}
#endif
