// qhull's user entry points and error exit (user.c)

#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <ctime>

#include "Qhull.h"

// 0x001d7e60
int qh_new_qhull(int dim, int numpoints, coordT* points, boolT ismalloc, const char* qhull_cmd, FILE* outfile, FILE* errfile)
{
    int exitcode, hulldim;
    boolT new_ismalloc;
    coordT* new_points;
    qh_meminit(errfile);
    if (strncmp(qhull_cmd, "qhull ", 6))
    {
        fprintf(errfile, "qh_new_qhull: start qhull_cmd argument with \"qhull \"\n");
        exit(1);
    }
    qh_initqhull_start(nullptr, stdout, stderr);
    if (qh_qh.IStracing >= 1)
        fprintf(qh_qh.ferr, "qh_new_qhull: build new Qhull for %d %d-d points with %s\n", numpoints, dim, qhull_cmd);
    exitcode = setjmp(qh_qh.errexit);
    if (!exitcode)
    {
        qh_qh.NOerrexit = False;
        qh_initflags(qhull_cmd);
        if (qh_qh.DELAUNAY)
            qh_qh.PROJECTdelaunay = True;
        if (qh_qh.HALFspace)
        {
            hulldim = dim - 1;
            qh_setfeasible(hulldim);
            new_points = qh_sethalfspace_all(dim, numpoints, points, qh_qh.feasible_point);
            new_ismalloc = True;
            if (ismalloc)
                MeMemory.Destroy(points);
        }
        else
        {
            hulldim = dim;
            new_points = points;
            new_ismalloc = ismalloc;
        }
        qh_init_B(new_points, numpoints, hulldim, new_ismalloc);
        qh_qhull();
        qh_check_output();
        if (outfile)
            qh_produce_output();
        if (qh_qh.VERIFYoutput && !qh_qh.STOPpoint && !qh_qh.STOPcone)
            qh_check_points();
    }
    qh_qh.NOerrexit = True;
    return exitcode;
}

// 0x001d81d0
void qh_errexit(int exitcode, facetT* facet, ridgeT* ridge)
{
    if (qh_qh.ERREXITcalled)
    {
        fprintf(qh_qh.ferr, "\nqhull error while processing previous error.  Exit program\n");
        exit(1);
    }
    qh_qh.ERREXITcalled = True;
    if (!qh_qh.QHULLfinished)
        qh_qh.hulltime = qh_clock() - qh_qh.hulltime;
    qh_errprint("ERRONEOUS", facet, nullptr, ridge, nullptr);
    fprintf(qh_qh.ferr, "\nWhile executing: %s | %s\n", qh_qh.rbox_command, qh_qh.qhull_command);
    fprintf(qh_qh.ferr, "Options selected for %s:\n%s\n", qh_version, qh_qh.qhull_options);
    if (qh_qh.furthest_id >= 0)
    {
        fprintf(qh_qh.ferr, "Last point added to hull was p%d.", qh_qh.furthest_id);
        if (zval_(Ztotmerge))
            fprintf(qh_qh.ferr, "  Last merge was #%d.", zval_(Ztotmerge));
        if (qh_qh.QHULLfinished)
            fprintf(qh_qh.ferr, "\nQhull has finished constructing the hull.");
        else if (qh_qh.POSTmerging)
            fprintf(qh_qh.ferr, "\nQhull has started post-merging.");
        fprintf(qh_qh.ferr, "\n");
    }
    if (qh_qh.FORCEoutput && (qh_qh.QHULLfinished || (!facet && !ridge)))
        qh_produce_output();
    else
    {
        if (exitcode != qh_ERRsingular && zval_(Zsetplane) > qh_qh.hull_dim + 1)
        {
            fprintf(qh_qh.ferr, "\nAt error exit:\n");
            qh_printsummary(qh_qh.ferr);
            if (qh_qh.PRINTstatistics)
            {
                qh_collectstatistics();
                qh_printstatistics(qh_qh.ferr, "at error exit");
                qh_memstatistics(qh_qh.ferr);
            }
        }
        if (qh_qh.PRINTprecision)
            qh_printstats(qh_qh.ferr, qhstat.precision, nullptr);
    }
    if (!exitcode)
        exitcode = qh_ERRqhull;
    else if (exitcode == qh_ERRsingular)
        qh_printhelp_singular(qh_qh.ferr);
    else if (exitcode == qh_ERRprec && !qh_qh.PREmerge)
        qh_printhelp_degenerate(qh_qh.ferr);
    if (qh_qh.NOerrexit)
    {
        fprintf(qh_qh.ferr, "qhull error while ending program.  Exit program\n");
        exit(1);
    }
    qh_qh.NOerrexit = True;
    longjmp(qh_qh.errexit, exitcode);
}

// 0x001d7fc0
void qh_errprint(const char* string, facetT* atfacet, facetT* otherfacet, ridgeT* atridge, vertexT* atvertex)
{
    int i;
    if (atfacet)
    {
        fprintf(qh_qh.ferr, "%s FACET:\n", string);
        qh_printfacet(qh_qh.ferr, atfacet);
    }
    if (otherfacet)
    {
        fprintf(qh_qh.ferr, "%s OTHER FACET:\n", string);
        qh_printfacet(qh_qh.ferr, otherfacet);
    }
    if (atridge)
    {
        fprintf(qh_qh.ferr, "%s RIDGE:\n", string);
        qh_printridge(qh_qh.ferr, atridge);
        if (atridge->top && atridge->top != atfacet && atridge->top != otherfacet)
            qh_printfacet(qh_qh.ferr, atridge->top);
        if (atridge->bottom && atridge->bottom != atfacet && atridge->bottom != otherfacet)
            qh_printfacet(qh_qh.ferr, atridge->bottom);
        if (!atfacet)
            atfacet = atridge->top;
        if (!otherfacet)
            otherfacet = otherfacet_(atridge, atfacet);
    }
    if (atvertex)
    {
        fprintf(qh_qh.ferr, "%s VERTEX:\n", string);
        qh_printvertex(qh_qh.ferr, atvertex);
    }
    if (qh_qh.fout && qh_qh.FORCEoutput && atfacet && !qh_qh.QHULLfinished && !qh_qh.IStracing)
    {
        fprintf(qh_qh.ferr, "ERRONEOUS and NEIGHBORING FACETS to output\n");
        for (i = 0; i < qh_PRINTEND; i++)
            qh_printneighborhood(qh_qh.fout, qh_qh.PRINTout[i], atfacet, otherfacet, !qh_ALL);
    }
}

// 0x001d8130
void qh_printfacetlist(facetT* facetlist, setT* facets, boolT printall)
{
    facetT *facet, **facetp;
    qh_printbegin(qh_qh.ferr, qh_PRINTfacets, facetlist, facets, printall);
    for (facet = facetlist; facet && facet->next; facet = facet->next)
        qh_printafacet(qh_qh.ferr, qh_PRINTfacets, facet, printall);
    for (facetp = qh_setelems<facetT>(facets); (facet = *facetp++);)
        qh_printafacet(qh_qh.ferr, qh_PRINTfacets, facet, printall);
    qh_printend(qh_qh.ferr, qh_PRINTfacets, facetlist, facets, printall);
}

// 0x001f01a0, the same empty code as qh_freestatistics
void qh_user_memsizes() {}
