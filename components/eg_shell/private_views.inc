static void private_open(eg_shell_t *s,unsigned tool){
    if(eg_lock.locked)return;
    private_reset(s,false);
    eg_managers_cancel(MAN(s));MAN(s)->view=HUB;
    priv.tool=tool;priv.book=tool==PRIV_VAULT;
    priv.deadline=s->now+300000000;
    push(s,SH_MANAGE);inspect_open(s,PRIVATE_VIEW);
}
static void private_gate(eg_shell_t *s){
    if(!eg_lock.book[0].configured && !eg_lock.book[0].broken){private_open(s,PRIV_PREFS);return;}
    private_reset(s,true);s->locked=false;
    eg_managers_cancel(MAN(s));MAN(s)->view=HUB;
    eg_ui_home(ui(s));s->depth=0;s->route=SH_HOME;s->page=0;
    changed(s);
}
static void private_list(eg_shell_t *s){
    private_code_end(s);private_discard();priv.screen=PRIV_LIST;priv.reveal=0;
    eg_wipe(&priv.draft,sizeof priv.draft);
    s->page=0;s->dirty=ALL_CELLS;
}
static unsigned private_match(eg_book_t *b,unsigned start){
    for(unsigned j=0;j<b->count;j++){
        unsigned i=(start+j)%b->count;
        eg_record_t *r=b->rows+i;
        if(priv.favorites && !r->favorite)continue;
        if(*priv.search && (r->private_card || !strstr(r->name,priv.search)))continue;
        return i;
    }
    return b->count;
}
static const char *private_title(void){
    return priv.tool==PRIV_PREFS?"Security":priv.book?"Vault":"IDWallet";
}
static const char *private_kind(unsigned kind){
    static const char *const kinds[]={"Note","Credential","Wi-Fi","API","Code","Custom","File","Key handle"};
    if(priv.book)return kinds[kind%8];
#ifdef EG_WALLET
    return eg_formats[kind%14];
#else
    return "Card";
#endif
}
static void private_rows(menu_t *p){
    eg_book_t *b=&eg_lock.book[priv.book];
#define P(a,c,...) row(p,a,c,__VA_ARGS__)
    if(b->broken){P(0,SH_DANGER,"Recovery required");return;}
    if(!priv.tool){
        P(0,SH_BLUE,b->configured?"Device PIN enabled":"PIN 6-12 digits");
        if(b->configured){
            P(LOCK_NOW,SH_TEAL,"Lock device now");
            P(CHANGE_KEY,SH_CARD,"Change device PIN");
            P(0,SH_DIM,"Lock on screen off");
        }else P(NEW_PIN,SH_TEAL,"Create device PIN");
        P(0,SH_DIM,"Denied %u",eg_lock.denied);
        P(0,SH_DIM,"Peak %u B",eg_lock.peak);
        P(0,SH_DIM,"Vault %u B",eg_private_limit(1));
        P(0,SH_DIM,"Cards %u B",eg_private_limit(0));
#ifdef EG_VAULT
        for(unsigned j=0;j<8;j++){
            unsigned entry=eg_lock.audit[(eg_lock.audit_next+7u-j)%8];
            if(entry)P(0,SH_DIM,"Tool %u %s",entry&15,entry&16?"allowed":"denied");
        }
#endif
        return;
    }
    if(!b->open){
        P(0,SH_BLUE,priv.book && eg_lock.permitted?"Permitted lock":b->configured?"Locked":
            priv.book?"Passphrase 12-64":"Set a PIN first");
        if(b->configured)P(AUTH,SH_TEAL,priv.book?"Unlock Vault":"Open with PIN");
        else{
            P(priv.book?NEW_SECRET:NEW_PIN,SH_TEAL,priv.book?"Create Vault (twice)":"Enter PIN twice");
            P(MEDIA_BACKUP,SH_CARD,priv.sd_backup?"Backup SD":"Backup internal");
            P(RESTORE_BOOK,SH_CARD,"Restore backup");
        }
        if(priv.book && eg_lock.permitted)P(SEAL,SH_DANGER,"Full lock");
        return;
    }
    if(priv.screen==PRIV_LIST){
        priv.index=private_match(b,priv.index);
        P(ADD_ROW,SH_TEAL,priv.book?"Add record":"Add card");
        if(priv.index<b->count){
            eg_record_t *r=b->rows+priv.index;
            P(OPEN_ROW,SH_BLUE,"%s%s",r->favorite?"* ":"",r->private_card?"Sensitive card":r->name);
            P(SELECT_NEXT,SH_CARD,"Next %u / %u",priv.index+1,b->count);
        }else P(0,SH_DIM,b->count?"No matches":"Nothing saved");
        P(SEARCH_BOOK,SH_CARD,*priv.search?"Clear search":"Search by name");
        if(!priv.book){
            P(FILTER_FAV,SH_CARD,priv.favorites?"All cards":"Favorites");
            P(IMPORT_BOOK,SH_CARD,"Import Catima");
            P(IMPORT_SD,SH_CARD,priv.volume?"Source SD":"Source internal");
        }else{
            P(PERMIT,SH_BLUE,"Permitted lock");
            P(CHANGE_KEY,SH_CARD,"Change passphrase");
        }
        P(SEAL,SH_DANGER,priv.book?"Full lock":"Close wallet");
        P(MEDIA_BACKUP,SH_CARD,priv.sd_backup?"Backup SD":"Backup internal");
        P(BACKUP_BOOK,SH_CARD,"Encrypted backup");
        P(0,SH_DIM,"%u / %u stored",b->count,b->capacity);
    }else if(priv.screen==PRIV_IMPORT){
        P(0,SH_BLUE,"%u cards ready",priv.pending);
        P(0,SH_CARD,"%u skipped",priv.skipped);
        P(0,SH_DIM,"PIN for each card");
        if(priv.applying)P(0,SH_TEAL,"%u added",priv.added);
        else if(priv.pending)P(IMPORT_ACCEPT,SH_TEAL,"Import selected");
        P(0,SH_DIM,"Source stays readable");
    }else if(priv.screen==PRIV_FORM){
        eg_record_t *r=&priv.draft;
        P(FIELD_NAME,SH_BLUE,"Name  %s",*r->name?r->name:"Required");
        P(FIELD_KIND,SH_CARD,"%s  %s",priv.book?"Type":"Symbol",private_kind(r->kind));
        P(FIELD_USER,SH_CARD,priv.book?"User / account":"Card number");
        if(priv.book && r->kind==6)P(FILE_LOAD,SH_BLUE,"Read vault-in.bin");
        else if(priv.book && r->kind==7)P(0,SH_DIM,"Non-exportable key");
        else P(FIELD_VALUE,SH_CARD,"%s %s",priv.book?"Secret":"Barcode",*r->value?"(set)":"");
        P(FIELD_NOTE,SH_CARD,"Notes");
        if(priv.book){
            static const char *const grants[]={"None","Wi-Fi","Maps","Add-ons","Panel"};
            P(FIELD_ORIGIN,SH_CARD,"Exact origin / SSID");
            if(r->kind<6)P(FIELD_GRANT,SH_CARD,"Permit  %s",grants[r->grant==1?1:r->grant==2?2:r->grant==4?3:r->grant==8?4:0]);
        }else{
            P(FIELD_PRIVATE,SH_CARD,"Sensitive  %s",r->private_card?"Yes":"No");
            P(FIELD_FAV,SH_CARD,"Favorite  %s",r->favorite?"Yes":"No");
            P(FIELD_EXPIRY,SH_CARD,"Expiry  %s",r->expiry);
            P(FIELD_CATEGORY,SH_CARD,"Group  %s",r->category);
            P(FIELD_ENCODING,SH_CARD,r->encoding?"US-ASCII":"UTF-8");
            P(FIELD_COLOR,SH_CARD,"Color %u",1+r->color);
        }
        P(SAVE_ROW,SH_TEAL,"Save");
    }else if(priv.screen==PRIV_DETAIL && priv.index<b->count){
        eg_record_t *r=b->rows+priv.index;
        P(0,r->color%2?SH_TEAL:SH_BLUE,"%s",r->name);
        P(0,SH_CARD,"%s",private_kind(r->kind));
        if(!priv.book && r->kind)P(SCAN_CODE,SH_TEAL,"Show barcode");
        if(!priv.book && r->reserved[0])P(PHOTO_FRONT,SH_CARD,"Front image");
        if(!priv.book && r->reserved[1])P(PHOTO_BACK,SH_CARD,"Back image");
#if defined(EG_VAULT) && !defined(ESP_PLATFORM)
        if(priv.book && r->grant)P(TRY_GRANT,SH_CARD,"Test mock access");
#endif
        if(priv.book && r->kind==6)P(FILE_EXPORT,SH_DANGER,"Plaintext export");
        else if(!priv.book || r->kind!=7)P(SHOW_VALUE,SH_CARD,priv.reveal?"Hide":"Reveal for 10 s");
        if(priv.reveal){
            P(0,SH_BLUE,"%.18s",priv.offset<strlen(r->user)?r->user+priv.offset:"");
            P(REVEAL_NEXT,SH_BLUE,"%.18s",r->value+priv.offset);
            P(0,SH_CARD,"%.18s",priv.offset<strlen(r->note)?r->note+priv.offset:"");
        }
        if(!priv.book){P(0,SH_CARD,"%s",r->category);P(0,SH_DIM,"Expiry %s",r->expiry);}
        if(!priv.book && priv.index)P(REORDER,SH_CARD,"Move to first");
        P(EDIT_ROW,SH_CARD,"Edit");
        P(REMOVE_ROW,SH_DANGER,"Delete");
    }
#undef P
}
