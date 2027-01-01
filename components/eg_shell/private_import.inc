/* The storage owner reads one capped staging file. No mount or format. */
static int private_import(eg_shell_t *s){
    eg_inspector_t *x=IX(s);
    unsigned rev=generation(x,priv.volume);
    const char *path="User/catima.csv";
    uint8_t disk=disk_id(x,priv.volume);
    eg_fs_info_t info;
    if(!rev || x->stage || !x->grant || eg_fs_stat(x->fs,disk,path,&info))return EG_MISSING;
    if(!info.size || info.size>32768 || info.size>=eg_private_limit(0)/3)return EG_FULL;
    eg_book_t *b=eg_lock.book;
    unsigned n=b->capacity-b->count;
    if(!n)return EG_FULL;
    char *text=calloc(1,(size_t)info.size+1);
    priv.incoming=calloc(n,sizeof(eg_record_t));priv.capacity=n;
    int rc=EG_BUSY;
    if(text && priv.incoming){
        eg_fs_handle_t h;
        if(!eg_fs_open(x->fs,IX_OWNER,disk,path,EG_FS_OPEN_READ,&h)){
            size_t total=0;
            while(total<info.size && generation(x,priv.volume)==rev){
                size_t chunk=x->grant(false),got=0;
                if(chunk>info.size-total)chunk=info.size-total;
                if(!chunk || eg_fs_read(x->fs,IX_OWNER,h,text+total,chunk,&got) || !got)break;
                total+=got;
            }
            rc=EG_IO;
            if(!eg_fs_close(x->fs,IX_OWNER,h) && total==info.size && !memchr(text,0,total)){
                int count=eg_catima(text,priv.incoming,n,&priv.skipped);
                if(count>=0){
                    priv.pending=count;priv.generation=rev;priv.screen=PRIV_IMPORT;rc=EG_OK;
                }else rc=EG_INVALID;
            }
        }
    }
    if(text){eg_wipe(text,info.size+1);free(text);}
    if(rc)private_discard();
    return rc;
}
static void private_step(eg_shell_t *s){
    eg_book_t *b=&eg_lock.book[0];
    if(generation(IX(s),priv.volume)!=priv.generation || !b->open){
        private_list(s);MAN(s)->message="Media changed";changed(s);return;
    }
    if(!priv.applying)return;
    eg_record_t *r=priv.incoming+priv.import_index;
    int rc=eg_record_save(0,b->count,r);
    if(!rc)priv.added++;
    else if(rc==EG_INVALID)priv.skipped++;
    else{priv.applying=false;MAN(s)->message=private_error(rc);changed(s);return;}
    if(++priv.import_index==priv.pending){
        bool skipped=priv.skipped!=0;
        private_list(s);MAN(s)->message=skipped?"Done with skips":"Imported";
    }
    changed(s);
}
static bool private_photo(const eg_record_t *r,unsigned side,unsigned width,unsigned height){
    if(!r->reserved[side] || width<48 || height<32)return false;
    eg_wallet_free(&symbol);
    symbol.bits=calloc(1,192);
    if(!symbol.bits)return false;
    symbol.width=48;symbol.height=32;
    symbol.scale=width/48<height/32?width/48:height/32;
    for(unsigned i=0;i<1536;i++)if(!(r->preview[side][i/8]&(128u>>(i%8))))symbol.bits[i/8]|=1u<<(i%8);
    return true;
}
