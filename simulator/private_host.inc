/* Separate encrypted objects. Interactive storage never reuses the mock
 * filesystem or stores key material in manager preferences. */
static struct {unsigned char data[98304];size_t n;} private_fake[6];
static int private_io(unsigned slot,bool write,void *data,size_t *n){
    if(slot>=6 || (write && (!data || !*n || *n>98304 || write_fault)))return EG_IO;
    if(!persist){
        size_t size=private_fake[slot].n;
        if(write){memcpy(private_fake[slot].data,data,*n);private_fake[slot].n=*n;return EG_OK;}
        if(!size)return EG_MISSING;
        if(data && *n<size)return EG_BUSY;
        if(data)memcpy(data,private_fake[slot].data,size);
        *n=size;return EG_OK;
    }
    char name[40],tmp[48];
    snprintf(name,sizeof name,"eg-private-%u.bin",slot);snprintf(tmp,sizeof tmp,"%s.tmp",name);
    FILE *file=fopen(write?tmp:name,write?"wb":"rb");
    if(!file)return !write && errno==ENOENT?EG_MISSING:EG_IO;
    if(!write){
        int err=fseek(file,0,SEEK_END);
        long length=ftell(file);rewind(file);
        int rc=err || length<=0 || length>98304?EG_IO:
            data && *n<(size_t)length?EG_BUSY:
            data && fread(data,1,length,file)!=(size_t)length?EG_IO:EG_OK;
        if(!rc)*n=length;
        fclose(file);return rc;
    }
    bool ok=fwrite(data,1,*n,file)==*n;
    if(fclose(file) || !ok)return EG_IO;
#ifdef _WIN32
    return MoveFileExA(tmp,name,MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)?EG_OK:EG_IO;
#else
    return rename(tmp,name)?EG_IO:EG_OK;
#endif
}
