/* Both real managers and SDK adapters run in one process. Only native
 * SDK calls, transport events and the physical medium are simulated. */
static void round_trip(eg_storage_t *s, uint8_t id)
{
    eg_fs_handle_t file;
    BYTE data[512];
    size_t n;
    memset(data,0xa5,sizeof(data));
    assert(!eg_fs_open(s,1,id,"data",EG_FS_OPEN_WRITE,&file));
    assert(!eg_fs_write(s,1,file,data,sizeof(data),&n) && n==512);
    assert(eg_storage_unmount(s,id)==ESP_ERR_INVALID_STATE);
    assert(!eg_fs_close(s,1,file));
    if(peer)peer_check();
    assert(!eg_fs_open(s,1,id,"data",EG_FS_OPEN_READ,&file));
    memset(data,0,sizeof(data));
    assert(!eg_fs_read(s,1,file,data,sizeof(data),&n) && n==512 && data[0]==0xa5);
    assert(!eg_fs_close(s,1,file));
}

static int coexist(const char *scenario, eg_resources_t *r, eg_storage_t *s, uint8_t id)
{
    peer_setup();
    assert(transfer(0)==ESP_ERR_INVALID_STATE && transfer(1)==ESP_ERR_INVALID_STATE);
    assert(!eg_sdmmc_live(0) && !eg_sdmmc_live(1));
    host_on=slot=true;
    assert(eg_storage_mount(s,id,true)==ESP_ERR_INVALID_STATE && !rail.on && !r->count);
    assert(!starts && !stops && slot);
    host_on=slot=false;
    if(!strcmp(scenario,"sd-first") || !strcmp(scenario,"wifi-rollback") ||
       !strcmp(scenario,"wifi-slot-fail")){
        assert(!eg_storage_mount(s,id,true));
        if(!strcmp(scenario,"wifi-slot-fail")){
            fail_slot=true;
            assert(peer_start(false)!=ESP_OK && slot && !peer && !stops);
            assert(r->count==9 && !eg_sdmmc_live(0));
            return 0;
        }
        if(!strcmp(scenario,"wifi-rollback")){
            assert(peer_start(true)!=ESP_OK && !peer && slot && r->count==8);
            round_trip(s,id);
        }
        assert(!peer_start(false));
    } else {
        assert(!peer_start(false));
        if(!strcmp(scenario,"sd-slot-fail")){
            fail_slot=true;
            assert(eg_storage_mount(s,id,true)==ESP_FAIL && !stops && peer);
            assert(r->count==9 && rail.on && !eg_sdmmc_live(1));
            assert(eg_storage_status(s,id)->state==EG_VOLUME_QUARANTINED);
            peer_blocked();
            return 0;
        }
        missing=true;
        assert(eg_storage_mount(s,id,true)==ESP_ERR_NOT_FOUND);
        assert(peer && !slot && !rail.on && r->count==1);
        peer_check();
        missing=false;
        fail_power=true;
        assert(eg_storage_mount(s,id,true)==ESP_FAIL && r->count==1);
        fail_power=false;
        assert(!eg_storage_mount(s,id,true));
    }
    assert(eg_sdmmc_live(0) && eg_sdmmc_live(1) && r->count==9);
    check_guards();
    assert(!eg_sdmmc_bind(r,7,8));
    assert(eg_resources_owner(r,(eg_resource_key_t){EG_RESOURCE_SDMMC,0})==7);
    assert(eg_resources_owner(r,(eg_resource_key_t){EG_RESOURCE_SDMMC,1})==8);
    round_trip(s,id);
    if(!strcmp(scenario,"transport-fault")){
        peer_fault();
        assert(!eg_storage_unmount(s,id) && peer && !slot && r->count==1);
        assert(!eg_storage_mount(s,id,false) && disk->status(0)==STA_PROTECT);
        assert(!eg_storage_unmount(s,id) && peer && !slot && r->count==1);
        return 0;
    }
    if(!strcmp(scenario,"count")){
        corrupt_count=true;
        assert(eg_storage_unmount(s,id)!=ESP_OK && slot && peer && r->count==9);
        return 0;
    }
    if(!strcmp(scenario,"sd-stop")){
        fail_stop=true;
        assert(eg_storage_unmount(s,id)==ESP_FAIL && slot && peer && rail.on && r->count==9);
        assert(!eg_sdmmc_live(0) && !eg_sdmmc_live(1));
        assert(transfer(1)==ESP_ERR_INVALID_STATE);
        return 0;
    }
    if(!strcmp(scenario,"wifi-hidden-stop")){
        /* Even a plausible final slot count must not mask a driver failure. */
        fail_stop=true;
        assert(peer_stop(false,false)!=ESP_OK && !peer && slot && rail.on && r->count==9);
        assert(!eg_sdmmc_live(0) && !eg_sdmmc_live(1));
        assert(transfer(0)==ESP_ERR_INVALID_STATE && transfer(1)==ESP_ERR_INVALID_STATE);
        return 0;
    }
    if(!strcmp(scenario,"wifi-stop")){
        assert(peer_stop(false,true)!=ESP_OK && peer && slot && r->count==9);
        assert(!eg_sdmmc_live(0) && !eg_sdmmc_live(1));
        return 0;
    }
    traffic_start();
    for(unsigned i=0;i<32;i++){
        assert(!eg_storage_unmount(s,id) && !slot && peer);
        assert(transfer(0)==ESP_ERR_INVALID_STATE);
        assert(!eg_storage_mount(s,id,true));
        round_trip(s,id);
    }
    traffic_stop();
    for(unsigned i=0;i<8;i++){
        assert(!peer_stop(i%2,false) && !peer && slot && r->count==8);
        round_trip(s,id);
        assert(!peer_start(false));
        assert(!eg_storage_unmount(s,id) && !slot && peer && r->count==1 && !rail.on);
        peer_check();
        assert(!eg_storage_mount(s,id,true));
        round_trip(s,id);
    }
    if(!strcmp(scenario,"sd-first")){
        assert(!eg_storage_unmount(s,id));
        assert(!peer_stop(true,false));
    }else{
        assert(!peer_stop(false,false));
        assert(!eg_storage_unmount(s,id));
    }
    assert(!host_on && !peer && !slot && !rail.on && !r->count && !disk);
    return 0;
}
