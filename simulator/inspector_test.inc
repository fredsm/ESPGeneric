/* Drive actual shell contacts. Validate file bytes and ownership separately
 * from the screenshots, including the intervals between owner iterations. */
static void select_sample(bool move)
{
    pick(209);pick(213);pick(move?228:227);pick(210);pick(229);pick(229);
}
static void finish_copy(void)
{
    unsigned guard=0;
    while(inspector.stage){
        assert(++guard<400);
        advance(10);
    }
    assert(!eg_fs_owner_has_handles(&volumes,IX_OWNER));
}
static void enter_letter(char c)
{
    if(shell.h<100){
        for(int i=0;i<c-'a';i++)pick(241);
        pick(242);pick(244);
    }else{assert(router.modal);paint();type_key(c);paint();type_key('!');}
}
static void inspector_test(void)
{
    disk_t *a=disks,*b=a+1;
    assert(shell.route==SH_TOOLS && media);
    assert(lookup(a,"User/diagnostics.txt"));
    assert(lookup(b,"User/hello.txt"));
    assert(!lookup(b,"User/.egcopy.tmp") && !lookup(b,"User/sample.bin"));
    pick(68);
    select_sample(true);
    assert(inspector.stage==1);
    inject(8);uint64_t before=inspector.position;advance(1000);
    assert(inspector.position==before);
    inject(8);inject(12);finish_copy();inject(12);
    assert(lookup(a,"User/sample.bin") && !lookup(b,"User/sample.bin"));
    assert(inspector.result && !strcmp(inspector.result,"Check temporary file"));
    pick(210);pick(240);pick(240);tap(1,false);
    /* Simulate an interrupted copy and a fresh browser instance on the same media. */
    select_sample(true);
    assert(inspector.stage==1);
    assert(!eg_fs_close_owner(&volumes,IX_OWNER));
    inspector.stage=0;inspector.pending=false;
    eg_shell_home(&shell);swipe('u');pick(68);pick(210);
    assert(inspector.orphan && lookup(a,"User/sample.bin"));
    pick(240);pick(240);assert(!lookup(b,"User/.egcopy.tmp"));tap(1,false);
    select_sample(true);
    assert(inspector.stage);inject(7);advance(10);
    assert(!inspector.stage && !eg_fs_owner_has_handles(&volumes,IX_OWNER));
    assert(lookup(a,"User/sample.bin"));inject(7);
    eg_shell_home(&shell);swipe('u');pick(68);
    inject(14);select_sample(false);inject(14);
    assert(!inspector.stage && !lookup(b,"User/sample.bin"));
    select_sample(false);
    assert(inspector.stage);tap(2,false);assert(shell.route==SH_HOME);
    finish_copy();
    node_t *source=lookup(a,"User/sample.bin"),*dest=lookup(b,"User/sample.bin");
    assert(source && dest && dest->n==source->n && !memcmp(source->bytes,dest->bytes,source->n));
    swipe('u');pick(68);select_sample(true);
    assert(!inspector.stage && lookup(a,"User/sample.bin"));
    assert(!delete_node(b,"User/sample.bin"));
    select_sample(true);finish_copy();
    assert(!lookup(a,"User/sample.bin") && lookup(b,"User/sample.bin"));
    pick(209);pick(219);
    enter_letter('a');
    assert(lookup(a,"User/a"));
    pick(213);pick(221);enter_letter('s');
    assert(lookup(a,"User/s") && !lookup(a,"User/a"));
    pick(213);pick(222);tap(1,false);assert(lookup(a,"User/s"));
    pick(222);pick(222);assert(!lookup(a,"User/s"));
    pick(220);enter_letter('a');assert(lookup(a,"User/a")->dir);
    pick(212);pick(222);pick(222);assert(lookup(a,"User/Notes/log.txt"));
    eg_shell_home(&shell);
    /* Repeatedly move both ways with synthetic connection activity on the
     * owner bus. Keep payload identity and handle cleanup as hard checks. */
    swipe('u');pick(68);
    double start=clock_us();
    for(unsigned pass=0;pass<32;pass++){
        unsigned src=1-(pass&1);
        pick(209+src);
        /* The free slot on internal media now contains the new folder. */
        if(!src){
            pick(215);
            pick(212);
        }else pick(213);
        assert(inspector.selected.size==8192);
        pick(228);pick(210-src);pick(229);pick(229);
        assert(inspector.stage);
        unsigned steps=0;
        while(inspector.stage){
            assert(++steps<400);
            assert(eg_events_post(&events,(eg_event_t){.type=EG_EVENT_CONNECTION_STATE,.detail=steps%2}));
            if(steps%8==0)inject(4);
            advance(5);
        }
        assert(!eg_fs_owner_has_handles(&volumes,IX_OWNER));
        node_t *copy=lookup(&disks[1-src],"User/sample.bin");
        assert(copy && copy->n==8192 && !lookup(&disks[src],"User/sample.bin"));
        for(unsigned j=0;j<copy->n;j++)assert(copy->bytes[j]==(uint8_t)j);
    }
    printf("verified_moves=32 bytes=262144 elapsed_us=%.0f\n",clock_us()-start);
    for(unsigned i=0;i<2;i++){
        pick(209+i);pick(211);pick(227);pick(209+i);pick(212);pick(223);
        pick(229);pick(229);finish_copy();
        assert(lookup(disks+i,i?"User/Notes/card.txt":"User/Notes/hello.txt"));
    }
    eg_shell_home(&shell);
    eg_managers_begin(&managers,MG_LAYOUT);
    inspector.exchange=0;inspector.slot=0;
    inject(12);
    assert(eg_managers_transfer(&managers,true)!=ESP_OK);
    inject(12);eg_managers_cancel(&managers);
    assert(!lookup(a,"User/layout1.eg") && lookup(a,"User/.egcopy.tmp"));
    swipe('u');pick(68);pick(209);pick(240);pick(240);
    assert(!lookup(a,"User/.egcopy.tmp"));
    eg_shell_home(&shell);
    eg_managers_begin(&managers,MG_LAYOUT);
    for(unsigned volume=0;volume<2;volume++)for(unsigned slot=0;slot<3;slot++){
        inspector.exchange=volume;inspector.slot=slot;
        managers.draft.layout.list=slot%2;
        assert(!eg_managers_transfer(&managers,true));
        assert(eg_managers_transfer(&managers,true)!=ESP_OK);
        managers.draft.layout.list^=1;
        assert(!eg_managers_transfer(&managers,false) && managers.draft.layout.list==slot%2);
    }
    lookup(b,"User/layout3.eg")->bytes[0]=0;
    assert(eg_managers_transfer(&managers,false)!=ESP_OK);
    eg_managers_cancel(&managers);
    assert(!eg_fs_owner_has_handles(&volumes,IX_OWNER));
    printf("inspector=%u shell=%u bytes, transfer and failure checks passed\n",
        (unsigned)sizeof(inspector),(unsigned)sizeof(shell));
}
