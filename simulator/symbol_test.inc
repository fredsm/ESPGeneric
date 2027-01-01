/* Test only generated public barcode vectors, never an open wallet. */
static void test_symbols(void){
    static const char *const values[]={"","SYNTHETIC","TEST123","5901234123457","96385074",
        "036000291452","ABC123","12345678","05096893","A1234B","ABC","DATA123","AZTEC123","PDF1234"};
    for(unsigned i=1;i<14;i++){
        eg_record_t r={.kind=i};
        strcpy(r.value,values[i]);
        eg_symbol_t grid={0};
        assert(eg_wallet_encode(&grid,&r,480,320));
        char name[36];snprintf(name,sizeof name,"test-%s.pgm",eg_formats[i]);
        FILE *f=fopen(name,"wb");assert(f);
        unsigned rows=grid.height==1?42:grid.height;
        fprintf(f,"P5\n%u %u\n255\n",grid.width*4,rows*4);
        for(unsigned y=0;y<rows*4;y++)for(unsigned x=0;x<grid.width*4;x++){
            unsigned j=(grid.height==1?0:y/4)*grid.width+x/4;
            fputc(grid.bits[j/8]&(1u<<(j%8))?0:255,f);
        }
        assert(!fclose(f));eg_wallet_free(&grid);
        assert(!eg_wallet_encode(&grid,&r,4,4) && !grid.bits);
    }
}
