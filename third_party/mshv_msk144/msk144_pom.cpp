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

