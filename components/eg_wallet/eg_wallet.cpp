/* Callisto 38e51cb portable symbols. LVGL 9.5.0 vendored QR and Code128
 * retain their own licenses. Only the module grid crosses into the renderer. */
#include "eg_wallet.h"
#include "callisto/idwallet_matrix.h"
#include "callisto/idwallet_pdf417.h"
#include "callisto/code128.h"
#include "callisto/qrcodegen.h"
#include <algorithm>
#include <cstring>
#include <cstdlib>
namespace idwallet {std::string linear_modules(const std::string&,const std::string&);}
const char *const eg_formats[]={"NONE","QR_CODE","CODE_128","EAN_13","EAN_8","UPC_A","CODE_39","ITF","UPC_E","CODABAR","CODE_93","DATA_MATRIX","AZTEC","PDF_417"};
void eg_wallet_free(eg_symbol_t *s){
    if(s->bits){eg_wipe(s->bits,(s->width*s->height+7)/8);free(s->bits);}
    *s={};
}
static bool grid(eg_symbol_t *s,unsigned w,unsigned h,unsigned screen,unsigned height){
    if(!w || !h || w>screen || h>height || w>1024 || h>512)return false;
    *s={w,h,std::min(screen/w,height/h),(uint8_t*)calloc((w*h+7)/8,1)};
    return s->bits!=nullptr;
}
static void mark(eg_symbol_t *s,unsigned x,unsigned y){
    unsigned i=y*s->width+x;s->bits[i/8]|=1u<<(i%8);
}
bool eg_wallet_encode(eg_symbol_t *s,const eg_record_t *r,unsigned w,unsigned h){
    using namespace idwallet;
    if(!s || !r)return false;
    eg_wallet_free(s);
    if(!r->kind || r->kind>=14 || r->value[256] || !*r->value)return false;
    std::string val(r->value),enc=r->encoding?"US-ASCII":"UTF-8";
    struct Clean {std::string &v;~Clean(){eg_wipe(&v[0],v.size());}} clean{val};
    if(r->encoding && val.find_first_not_of("0123456789")!=std::string::npos)
        for(unsigned char c:val)if(c>127)return false;
    if(r->kind==1){
        const size_t n=qrcodegen_BUFFER_LEN_FOR_VERSION(12);
        uint8_t *a=(uint8_t*)calloc(2,n);
        if(!a)return false;
        bool ok=qrcodegen_encodeText(val.c_str(),a,a+n,qrcodegen_Ecc_LOW,1,12,qrcodegen_Mask_AUTO,true);
        unsigned d=ok?qrcodegen_getSize(a+n):0;
        ok=ok && grid(s,d+8,d+8,w,h);
        if(ok)for(unsigned y=0;y<d;y++)for(unsigned x=0;x<d;x++)
            if(qrcodegen_getModule(a+n,x,y))mark(s,x+4,y+4);
        eg_wipe(a,n*2);free(a);return ok;
    }
    if(r->kind==13){
        Pdf417Symbol p;
        if(!pdf417_encode(val,enc,w,h,p) || !grid(s,p.width(),p.height(),w,h))return false;
        for(unsigned y=0;y<p.rows;y++){
            auto line=pdf417_row(p,y);
            for(unsigned x=0;x<line.size();x++)if(line[x]=='1')
                for(unsigned i=0;i<3;i++)mark(s,x,y*3+i+2);
            eg_wipe(&line[0],line.size());
        }
        return true;
    }
    if(r->kind>=11){
        MatrixSymbol a;
        if(!(r->kind==11?datamatrix_encode(val,enc,a):aztec_encode(val,enc,a)) ||
            !grid(s,a.size+8,a.size+8,w,h))return false;
        for(unsigned y=0;y<a.size;y++)for(unsigned x=0;x<a.size;x++)if(a.dark(x,y))mark(s,x+4,y+4);
        return true;
    }
    std::string line;
    if(r->kind==2){
        if(val.size()>64)return false;
        for(unsigned char c:val)if(c<32 || c>126)return false;
        line.resize(code128_estimate_len(val.c_str()));
        size_t n=code128_encode_raw(val.c_str(),&line[0],line.size());
        if(!n || n>line.size())return false;
        line.resize(n);
    }else line=linear_modules(eg_formats[r->kind],val);
    Clean wipe{line};
    if(!grid(s,line.size(),1,w,h))return false;
    for(unsigned x=0;x<line.size();x++)if(r->kind==2?line[x]!=0:line[x]=='1')mark(s,x,0);
    return true;
}
