/* Private screens share the shell's gesture, keyboard and rendering owners. */
#include "eg_lock.h"
static eg_inspector_t *private_owner;
#include <stdlib.h>
#ifdef EG_VAULT
#include "eg_vault.h"
#endif
#ifdef EG_WALLET
#include "eg_wallet.h"
static eg_symbol_t symbol;
#endif
enum { PRIVATE_VIEW=34, DEVICE_GATE=18, SECURITY=19,
    AUTH=40, NEW_PIN, NEW_SECRET, LOCK_NOW, ADD_ROW, OPEN_ROW, EDIT_ROW, REMOVE_ROW,
    FIELD_NAME,FIELD_VALUE,FIELD_USER,FIELD_NOTE,FIELD_ORIGIN,FIELD_KIND,FIELD_GRANT,
    FIELD_PRIVATE,FIELD_FAV,SAVE_ROW,SHOW_VALUE,SCAN_CODE,CLOSE_CODE,PERMIT,SEAL,
    BACKUP_BOOK,RESTORE_BOOK,CHANGE_KEY,SELECT_NEXT,SEARCH_BOOK,IMPORT_BOOK,FIELD_EXPIRY,
    FIELD_CATEGORY,FIELD_ENCODING,FIELD_COLOR,REORDER,KEY_OLD,KEY_NEW,KEY_CONFIRM,
    APPROVE_VIEW,APPROVE_EDIT,APPROVE_DELETE,UNLOCK_DEVICE,APPROVE_BACKUP,REVEAL_NEXT,
    FILTER_FAV,IMPORT_ACCEPT,IMPORT_NEXT,PHOTO_FRONT,PHOTO_BACK,IMPORT_SD,MEDIA_BACKUP,FILE_LOAD,FILE_EXPORT,TRY_GRANT,APPROVE_EXPORT };
enum { PRIV_PREFS,PRIV_VAULT,PRIV_WALLET };
enum { PRIV_LIST,PRIV_DETAIL,PRIV_FORM,PRIV_SCAN,PRIV_IMPORT };
static struct {
    unsigned epoch,revision,record;
    unsigned tool,screen,field,index,book,offset;
    unsigned volume,generation,pending,skipped,capacity,import_index,added;
    eg_record_t *incoming;
    bool applying,sd_backup,waiting;
    uint64_t deadline,reveal;
    int brightness;
    bool fresh,changing,favorites;
    char input[257],work[257],first[65],old[65],search[41];
    eg_record_t draft;
} priv;
static bool private_view(eg_shell_t *s){return s->route==SH_MANAGE && MAN(s)->view==PRIVATE_VIEW;}
bool eg_shell_private(eg_shell_t *s){
    return eg_lock.locked || priv.field || (s->router->modal && s->keyboard->sensitive) ||
        (private_view(s) && (priv.screen!=PRIV_LIST || eg_lock.book[priv.book].open));
}
#ifdef EG_WALLET
static void private_light(eg_shell_t *s,int value){
    eg_managers_t *m=MAN(s);
    if(value<0 || !m->io.apply || !(s->services->writable&(1u<<SH_LIGHT)))return;
    m->draft=m->live;
    m->draft.display.brightness=value;
    if(s->services->value[SH_TIMEOUT]>=0)m->draft.display.timeout=s->services->value[SH_TIMEOUT];
    (void)m->io.apply(MG_DISPLAY,&m->draft);
}
#endif
static void private_code_end(eg_shell_t *s){
#ifdef EG_WALLET
    if(priv.screen==PRIV_SCAN){
        eg_wallet_free(&symbol);
        if(priv.brightness>=0 && s->services->value[SH_LIGHT]!=priv.brightness){
            private_light(s,priv.brightness);
        }
        priv.screen=PRIV_DETAIL;
    }
#else
    (void)s;
#endif
}
static void private_discard(void){
    if(priv.incoming){
        eg_wipe(priv.incoming,priv.capacity*sizeof(eg_record_t));
        free(priv.incoming);priv.incoming=NULL;
    }
    priv.applying=false;priv.pending=priv.skipped=priv.import_index=priv.added=0;
}
static void private_reset(eg_shell_t *s,bool all){
    if(priv.waiting)eg_auth_cancel();
    if(priv.field && s->router->modal)eg_keyboard_modal_close(s->modal);
    if(priv.field)s->naming=false;
    private_code_end(s);private_discard();
    eg_wipe(&priv,sizeof priv);
    if(all)eg_lock_all();
    else{
        eg_lock_close(0);
        if(!eg_lock.permitted)eg_lock_close(1);
    }
    eg_wipe(s->cells,sizeof s->cells);s->dirty=ALL_CELLS;
    s->click_due=0;s->contact=s->key=0;
}
static void private_gate(eg_shell_t *s);
static void private_tick(eg_shell_t *s);
static void private_open(eg_shell_t *,unsigned);
static void private_input(eg_shell_t *,unsigned);
