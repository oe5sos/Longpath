/* The algorithms, source code, look-and-feel of WSJT-X and related
 * programs, and protocol specifications for the modes FSK441, FT8, JT4,
 * JT6M, JT9, JT65, JTMS, QRA64, ISCAT, MSK144, are Copyright © 2001-2017
 * by one or more of the following authors: Joseph Taylor, K1JT; Bill
 * Somerville, G4WJS; Steven Franke, K9AN; Nico Palermo, IV3NWV; Greg Beam,
 * KI7MT; Michael Black, W9MDB; Edson Pereira, PY2SDR; Philip Karn, KA9Q;
 * and other members of the WSJT Development Group.
 *
 * MSHV MSK144 Decoder
 * Rewritten into C++ and modified by Hrisimir Hristov, LZ2HV 2015-2017
 * May be used under the terms of the GNU General Public License (GPL)
 */

// =================================================================
// Modification history (Longpath):
//   2026-11-04 — Die acht Hilfsfunktionen, die MSK144 aus MSHVs
//                Sammelklasse `PomAll` braucht, hier herausgeloest.
//                Aus `HvDecoderMs/decoderpom.cpp` [MSHV 2.76.7],
//                Zeile fuer Zeile unveraendert bis auf zweierlei:
//                  * `` faellt weg (freie Funktionen)
//                  * `mshv_cdouble` wird `mshv_cdouble`
//                    (siehe mshv_complex.h -- C99-Komplexe gibt es
//                    in C++ bei Clang nicht)
//                Martin Fischer (OE5SOS), KI-gestuetzt ueber
//                Anthropic Claude (Claude Code).
// =================================================================
//
// Warum nur acht: der MSK144-Dekoder ruft aus `PomAll` genau diese
// acht. Die Sammelklasse selbst hat weit ueber hundert Methoden und
// haengt an MSHVs Gott-Klasse; sie mitzunehmen hiesse, den halben
// MSHV-Baum zu uebernehmen. Gemessen am 2026-11-04, siehe
// MSK144-PROVENANCE.md.

#include "msk144_pom.h"

#include <cmath>

void cshift1(mshv_cdouble *a,int cou_a,int ish)
{
    //HV for single shift vareable
    //Left Shift 	ISHFT 	ISHFT(N,M) (M > 0) 	<< 	n<<m 	n shifted left by m bits
    //Right Shift 	ISHFT 	ISHFT(N,M) (M < 0) 	>> 	n>>m 	n shifted right by m bits
    //mshv_cdouble t[cou_a];  //garmi hv v1.42
    //mshv_cdouble t[cou_a*2+ish+50];  //garmi hv v1.43 ok
    mshv_cdouble *t = new mshv_cdouble[cou_a+100]; //garmi pri goliam count hv v1.43 correct ok
    for (int i=0; i< cou_a; i++) t[i]=a[i];
    if (ish>0)
    {
        for (int i = 0; i <  cou_a; i++)
        {
            if (i+ish<cou_a) a[i]=t[i+ish];
            else a[i]=t[i+ish-cou_a];
        }
    }
    if (ish<0)
    {
        for (int i = 0; i <  cou_a; i++)
        {
            if (i+ish<0) a[i]=t[i+ish+cou_a];
            else a[i]=t[i+ish];
        }
    }
    delete [] t;
}

void indexx_msk(double *arr,int n,int *indx)
{
    int M=7;
    const int NSTACK=50;
    //integer n,indx(n)
    //real arr(n)
    int i,indxt,ir,itemp,j,jstack,k,l;
    int istack[NSTACK+50];//v1.46 +5
    double a;

    for (j = 0; j <= n; j++)
    {//do j=1,n
        indx[j]=j;
    }

    jstack=-1;//-1-hv 0;
    l=0;//l=1;
    ir=n; //c++   ==.EQ. !=.NE. >.GT. <.LT. >=.GE. <=.LE.
c1:
    if (ir-l<M)
    {
        for (j = l+1; j <= ir; j++)
        {//do j=l+1,ir
            indxt=indx[j];
            a=arr[indxt];
            for (i = j-1; i >= 0; i--)
            {//do i=j-1,1,-1
                if (arr[indx[i]]<=a) goto c2;
                indx[i+1]=indx[i];
            }
            i=-1;//-1-hv 0;
c2:
            indx[i+1]=indxt;
            //if(indxt>350 || indxt<5)
            //qDebug()<<"indxt="<<indxt<<"max="<<n;
        }
        if (jstack<1) return;//2.76 if (jstack==-1) return;//-1-hv 0;

        ir=istack[jstack];
        l=istack[jstack-1];
        jstack=jstack-2;
    }
    else
    {
        k=(l+ir)/2;
        itemp=indx[k];
        indx[k]=indx[l+1];
        indx[l+1]=itemp;

        if (arr[indx[l+1]]>arr[indx[ir]])
        {
            itemp=indx[l+1];
            indx[l+1]=indx[ir];
            indx[ir]=itemp;
        }
        //c++   ==.EQ. !=.NE. >.GT. <.LT. >=.GE. <=.LE.
        if (arr[indx[l]]>arr[indx[ir]])
        {
            itemp=indx[l];
            indx[l]=indx[ir];
            indx[ir]=itemp;
        }

        if (arr[indx[l+1]]>arr[indx[l]])
        {
            itemp=indx[l+1];
            indx[l+1]=indx[l];
            indx[l]=itemp;
        }

        i=l+1;
        j=ir;
        indxt=indx[l];
        a=arr[indxt];
c3:    //continue
        i=i+1;
        if (arr[indx[i]]<a) goto c3;

c4:    //continue
        j=j-1;
        if (j<0) j=0;//2.76 qDebug()<<j;
        if (arr[indx[j]]>a) goto c4;
        if (j<i) goto c5;
        itemp=indx[i];
        indx[i]=indx[j];
        indx[j]=itemp;
        goto c3;

c5:
        indx[l]=indx[j];
        indx[j]=indxt;
        jstack=jstack+2;
        if (jstack>NSTACK) return;//stop //'NSTACK too small in indexx'
        if (ir-i+1>=j-l)
        {
            istack[jstack]=ir;
            istack[jstack-1]=i;
            ir=j-1;
        }
        else
        {
            istack[jstack]=j-1;
            istack[jstack-1]=l;
            l=i;
        }
    }
    goto c1;
}

int maxloc_da_beg_to_end(double*a,int a_beg,int a_end)
{
    double max = a[a_beg];
    int loc = a_beg;
    for (int i = a_beg; i < a_end; ++i)
    {
        if (a[i]>max)
        {
            loc = i;
            max = a[i];
        }
    }
    return loc;
}

int maxloc_da_end_to_beg(double*a,int a_beg,int a_end)
{
    double max = a[a_end-1];
    int loc = a_end-1;
    for (int i = a_end-1; i >= a_beg; --i)
    {
        if (a[i]>max)
        {
            loc = i;
            max = a[i];
        }
    }
    return loc;
}

double maxval_da_beg_to_end(double*a,int a_beg,int a_end)
{
    double max = a[a_beg];
    for (int i = a_beg; i < a_end; ++i)
    {
        if (a[i]>max)
        {
            max = a[i];
        }
    }
    return max;
}

mshv_cdouble sum_dca_mplay_conj_dca(mshv_cdouble *a,int a_beg,int a_end,mshv_cdouble *b)
{
    mshv_cdouble sum = 0.0+0.0*mshv_I;
    int b_c = 0;
    for (int i = a_beg; i < a_end; i++)//1.68 i++ ok
    {
        sum+=a[i]*conj(b[b_c]);
        b_c++;
    }
    return sum;
}

void zero_double_beg_end(double*d,int begin,int end)
{
    for (int i = begin; i<end; ++i) d[i]=0.0;
}

void zero_double_comp_beg_end(mshv_cdouble*d,int begin,int end)
{
    for (int i = begin; i<end; ++i) d[i]=0.0+0.0*mshv_I;
}


// ── Von `DecoderMs` selbst, nicht aus `PomAll` ─────────────────────
//
// Diese zwei ruft der MSK144-Dekoder ohne Praefix, weil sie upstream
// Methoden der Sammelklasse sind. Herkunft steht je Funktion dabei.

// From MSHV decoderms.cpp:DecoderMs::zero_int_beg_end [2.76.7]
void zero_int_beg_end(int* d, int begin, int end)
{
    for (int i = begin; i < end; i++) {
        //d[i]=0.0;
        d[i] = 0;
        //qDebug()<<i;
    }
}

// From MSHV decoderjtms.cpp:DecoderMs::dot_product_da_da [2.76.7]
// -- in der JTMS-Datei, nicht in der MSK-Datei; mehrere Dekoder
// teilen sie.
double dot_product_da_da(double* a, double* b, int size, int offset_b)
{
    double sum = 0;
    int i;
    //If the vectors are INTEGER or REAL -> DOT_PRODUCT(VECTOR_A, VECTOR_B) = SUM(VECTOR_A*VECTOR_B)
    for (i = 0; i < size; i++) {
        sum += a[i] * b[i + offset_b];
    }
    return sum;
}

// ── Kleinste Quadrate, fuer den Entzerrer ──────────────────────────
//
// `polyfit` und das `determ`, von dem sie abhaengt -- aus
// `decoderpom.cpp` [2.76.7], unveraendert bis auf das weggefallene
// `PomAll::`.
//
// **`determ` enthaelt `goto`**, und Longpaths Stilvorgabe verbietet
// das (`CLAUDE.md` §C++ Style Guide). Es bleibt trotzdem stehen:
// die Vorgabe gilt fuer Longpath-Code, nicht fuer uebernommenen.
// Die Sprungmarken `c31`/`c41`/`c60` sind die Zeilennummern des
// Fortran-Originals (Bevington, `DETERM`) -- wer diesen
// Kontrollfluss "aufraeumt", vergleicht nicht mehr mit dem Original
// und kann es nicht mehr nachpruefen.
//
// `determ` ist hier nicht in msk144_pom.h deklariert: nur `polyfit`
// ruft sie, und die steht in derselben Datei.

// From MSHV decoderpom.cpp:PomAll::determ [2.76.7]
double determ(double array_[10][10],int norder)
{
    //real*8 function determ(array,norder)
    //implicit real*8 (a-h,o-z)
    //real*8 array(10,10)
    double determ=1.0;
    for (int k = 0; k<norder; k++)
    {//do k=1,norder
        if (array_[k][k]!=0) goto c41;
        int j;
        for (j = k; j<norder; j++)
        {//do j=k,norder
            if (array_[j][k]!=0) goto c31;
        }
        determ=0.0;
        goto c60;
c31:
        for (int i = k; i<norder; i++)
        {//do i=k,norder
            double s8tt=array_[j][i];
            array_[j][i]=array_[k][i];
            array_[k][i]=s8tt;
        }
        determ=-1.0*determ;
c41:
        determ=determ*array_[k][k];
        if (k<norder-1)   //hv -1 if(k.lt.norder) then
        {
            int k1=k+1;

            for (int i = k1; i<norder; i++)
            {//do i=k1,norder
                for (j = k1; j<norder; j++)
                {//do j=k1,norder
                    //array(i,j)=array(i,j)-array(i,k)*array(k,j)/array(k,k)
                    double tarr = array_[k][k];//2.76
                    if (tarr==0.0) tarr = 0.000001;//qDebug()<<"zero="<<array_[k][k];
                    array_[j][i]=array_[j][i]-array_[k][i]*array_[j][k]/tarr;//array_[j][i]=array_[j][i]-array_[k][i]*array_[j][k]/array_[k][k];
                }
            }
        }
    }
c60:
    //qDebug()<<determ;
    return determ;
}
// From MSHV decoderpom.cpp:PomAll::polyfit [2.76.7]
void polyfit(double*x,double*y,double*sigmay,int npts,int nterms,int mode,double*a,double &chisqr)
{
    //subroutine polyfit(x,y,sigmay,npts,nterms,mode,a,chisqr)
    //implicit real*8 (a-h,o-z)
    //real*8 x(npts), y(npts), sigmay(npts), a(nterms)
    //real*8 sumx(10), sumy(10), array(10,10)
    double sumx[10];
    double sumy[10];
    double array_[10][10];
    //double sigmay[npts];

    //! Accumulate weighted sums
    int nmax = 2*nterms-1;//hv -1=0
    zero_double_beg_end(sumx,0,10);
    zero_double_beg_end(sumy,0,10);
    double chisq=0.0;
    for (int i = 0; i<npts; i++)
    {//do i=1,npts //c++   ==.EQ. !=.NE. >.GT. <.LT. >=.GE. <=.LE.
        double xi=x[i];
        double yi=y[i];
        double weight=0.0;
        if (mode<0)
        {
            double yi0 = yi;
            if (yi0==0.0) yi0=0.000001;//2.76
            weight=1.0/fabs(yi0);
        }
        else if (mode==0) weight=1.0;
        else
        {
            double si2 = sigmay[i]*sigmay[i];
            if (si2==0.0) si2=0.000001;//2.76
            weight=1.0/(si2);//weight=1./sigmay(i)**2
        }
        //qDebug()<<"weight"<<weight<<sigmay[i];

        double xterm=weight;
        for (int n = 0; n<nmax; n++)
        {//do n=1,nmax
            sumx[n]=sumx[n]+xterm;
            xterm=xterm*xi;
            //qDebug()<<"chisq"<<sumx[n]<<xterm<<xi<<n;
        }
        double yterm=weight*yi;
        for (int n = 0; n<nterms; n++)
        {//do n=1,nterms
            sumy[n]=sumy[n]+yterm;
            yterm=yterm*xi;
        }
        chisq+=weight*(yi*yi); //chisq=chisq+weight*yi**2
    }

    //! Construct matrices and calculate coefficients
    for (int j = 0; j<nterms; j++)
    {//do j=1,nterms
        for (int k = 0; k<nterms; k++)
        {//do k=1,nterms
            int n=j+k-0;//-1
            array_[k][j]=sumx[n];
            //qDebug()<<n;
        }
    }

    double delta=determ(array_,nterms); //qDebug()<<"delta="<<delta;
    if (delta==0.0)
    {
        chisqr=0.0;
        zero_double_beg_end(a,0,5);
    }
    else
    {
        for (int l = 0; l<nterms; l++)
        {//do l=1,nterms
            for (int j = 0; j<nterms; j++)
            {//do j=1,nterms
                for (int k = 0; k<nterms; k++)
                {//do k=1,nterms
                    int n=j+k-0; // -1
                    array_[k][j]=sumx[n];
                }
                array_[l][j]=sumy[j];
            }
            a[l]=determ(array_,nterms)/delta;
        }

        //! Calculate chi square
        for (int j = 0; j<nterms; j++)
        {//do j=1,nterms
            chisq-=2.0*a[j]*sumy[j];  //chisq=chisq-2*a(j)*sumy(j)
            for (int k = 0; k<nterms; k++)
            {//do k=1,nterms
                int n=j+k-0;   // -1
                chisq+=a[j]*a[k]*sumx[n]; //chisq=chisq+a(j)*a(k)*sumx(n)
            }
        }
        double free=npts-nterms; //qDebug()<<"free"<<free;
        if (free==0.0) free=1.0;// no devide by zero
        chisqr=chisq/free;
        //qDebug()<<chisq<<free;
    } //qDebug()<<"chisq"<<a[0]<<a[1]<<a[2]<<a[3]<<a[4];
}