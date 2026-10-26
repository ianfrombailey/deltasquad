// qhull's main algorithm (qhull.c)

#include <cmath>
#include <cstdlib>
#include <cstring>
#include <ctime>

#include "Qhull.h"

// 0x001fd0a0
void qh_qhull()
{
    int numoutside;
    qh_qh.hulltime = qh_clock();
    if (qh_qh.RERUN || qh_qh.JOGGLEmax < REALmax / 2)
        qh_build_withrestart();
    else
    {
        qh_initbuild();
        qh_buildhull();
    }
    if (!qh_qh.STOPpoint && !qh_qh.STOPcone)
    {
        if (qh_qh.ZEROall_ok && !qh_qh.TESTvneighbors && qh_qh.MERGEexact)
            qh_checkzero(qh_ALL);
        if (qh_qh.ZEROall_ok && !qh_qh.TESTvneighbors && !qh_qh.WAScoplanar)
        {
            if (qh_qh.IStracing >= 2)
                fprintf(qh_qh.ferr,
                        "qh_qhull: all facets are clearly convex and no coplanar points.  Post-merging and check of maxout not needed.\n");
        }
        else
        {
            if (qh_qh.MERGEexact || (qh_qh.hull_dim > qh_DIMreduceBuild && qh_qh.PREmerge))
                qh_postmerge("First post-merge", qh_qh.premerge_centrum, qh_qh.premerge_cos, (qh_qh.POSTmerge ? False : qh_qh.TESTvneighbors));
            else if (!qh_qh.POSTmerge && qh_qh.TESTvneighbors)
                qh_postmerge("For testing vertex neighbors", qh_qh.premerge_centrum, qh_qh.premerge_cos, True);
            if (qh_qh.POSTmerge)
                qh_postmerge("For post-merging", qh_qh.postmerge_centrum, qh_qh.postmerge_cos, qh_qh.TESTvneighbors);
            if (qh_qh.visible_list == qh_qh.facet_list)
            {
                qh_qh.findbestnew = True;
                qh_partitionvisible(!qh_ALL, &numoutside);
                qh_qh.findbestnew = False;
                qh_deletevisible();
                qh_resetlists(False);
            }
            if (qh_qh.DOcheckmax)
            {
                if (qh_qh.REPORTfreq)
                {
                    qh_buildtracing(nullptr, nullptr);
                    fprintf(qh_qh.ferr, "\nTesting all coplanar points.\n");
                }
                qh_check_maxout();
            }
        }
    }
    if (qh_qh.KEEPnearinside && !qh_qh.maxoutdone)
        qh_nearcoplanar();
    if (qh_setsize((setT*)qhmem.tempstack) != 0)
    {
        fprintf(qh_qh.ferr, "qhull internal error (qh_qhull): temporary sets not empty (%d)\n", qh_setsize((setT*)qhmem.tempstack));
        qh_errexit(qh_ERRqhull, nullptr, nullptr);
    }
    qh_qh.hulltime = qh_clock() - qh_qh.hulltime;
    qh_qh.QHULLfinished = True;
    if (qh_qh.IStracing >= 1)
        fprintf(qh_qh.ferr, "qh_qhull: algorithm completed\n");
}

// 0x001fc4a0
boolT qh_addpoint(pointT* furthest, facetT* facet, boolT checkdist)
{
    int goodvisible, goodhorizon;
    vertexT* vertex;
    facetT* newfacet;
    realT dist, newbalance, pbalance;
    boolT isoutside = False;
    int numpart, numpoints, numnew, firstnew;
    qh_qh.maxoutdone = False;
    if (qh_pointid(furthest) == -1)
        qh_setappend(&qh_qh.other_points, furthest);
    if (!facet)
    {
        fprintf(qh_qh.ferr, "qh_addpoint: NULL facet.  Use qh_findbestfacet\n");
        qh_errexit(qh_ERRqhull, nullptr, nullptr);
    }
    if (checkdist)
    {
        facet = qh_findbest(furthest, facet, !qh_ALL, False, !qh_NOupper, &dist, &isoutside, &numpart);
        zadd_(Zpartition, numpart);
        if (!isoutside)
        {
            zinc_(Znotmax);
            facet->notfurthest = True;
            qh_partitioncoplanar(furthest, facet, &dist);
            return True;
        }
    }
    qh_buildtracing(furthest, facet);
    if (qh_qh.STOPpoint < 0 && qh_qh.furthest_id == -qh_qh.STOPpoint - 1)
    {
        facet->notfurthest = True;
        return False;
    }
    qh_findhorizon(furthest, facet, &goodvisible, &goodhorizon);
    if (qh_qh.ONLYgood && !(goodvisible + goodhorizon) && !qh_qh.GOODclosest)
    {
        zinc_(Znotgood);
        facet->notfurthest = True;
        qh_resetlists(False);
        return True;
    }
    zinc_(Zprocessed);
    firstnew = qh_qh.facet_id;
    vertex = qh_makenewfacets(furthest);
    qh_makenewplanes();
    numnew = qh_qh.facet_id - firstnew;
    newbalance = numnew - (realT)(qh_qh.num_facets - qh_qh.num_visible) * qh_qh.hull_dim / qh_qh.num_vertices;
    wadd_(Wnewbalance, newbalance);
    wadd_(Wnewbalance2, newbalance * newbalance);
    if (qh_qh.ONLYgood && !qh_findgood(qh_qh.newfacet_list, goodhorizon) && !qh_qh.GOODclosest)
    {
        for (newfacet = qh_qh.newfacet_list; newfacet && newfacet->next; newfacet = newfacet->next)
            qh_delfacet(newfacet);
        qh_delvertex(vertex);
        qh_resetlists(True);
        zinc_(Znotgoodnew);
        facet->notfurthest = True;
        return True;
    }
    if (qh_qh.ONLYgood)
        qh_attachnewfacets();
    qh_matchnewfacets();
    qh_updatevertices();
    if (qh_qh.STOPcone && qh_qh.furthest_id == qh_qh.STOPcone - 1)
    {
        facet->notfurthest = True;
        return False;
    }
    if (qh_qh.PREmerge || qh_qh.MERGEexact)
    {
        qh_premerge(vertex, qh_qh.premerge_centrum, qh_qh.premerge_cos);
        if (zval_(Ztotmerge) > qh_USEfindbestnew)
            qh_qh.findbestnew = True;
        else
        {
            for (newfacet = qh_qh.newfacet_list; newfacet && newfacet->next; newfacet = newfacet->next)
            {
                if (!newfacet->simplicial)
                {
                    qh_qh.findbestnew = True;
                    break;
                }
            }
        }
    }
    else if (qh_qh.BESToutside)
        qh_qh.findbestnew = True;
    qh_partitionvisible(!qh_ALL, &numpoints);
    qh_qh.findbestnew = False;
    qh_qh.findbest_notsharp = False;
    zinc_(Zpbalance);
    pbalance = numpoints - (realT)qh_qh.hull_dim * (qh_qh.num_points - qh_qh.num_vertices) / qh_qh.num_vertices;
    wadd_(Wpbalance, pbalance);
    wadd_(Wpbalance2, pbalance * pbalance);
    qh_deletevisible();
    zmax_(Zmaxvertex, qh_qh.num_vertices);
    qh_qh.NEWfacets = False;
    if (qh_qh.IStracing >= 4)
        qh_printfacetlist(qh_qh.newfacet_list, nullptr, True);
    if (qh_qh.CHECKfrequently)
    {
        if (qh_qh.num_facets < 50)
            qh_checkpolygon(qh_qh.facet_list);
        else
            qh_checkpolygon(qh_qh.newfacet_list);
    }
    if (qh_qh.STOPpoint > 0 && qh_qh.furthest_id == qh_qh.STOPpoint - 1)
        return False;
    qh_resetlists(True);
    if (qh_qh.IStracing >= 2)
        fprintf(qh_qh.ferr, "qh_addpoint: added p%d new facets %d new balance %2.2g point balance %2.2g\n", qh_pointid(furthest), numnew, newbalance,
                pbalance);
    if (qh_qh.hull_dim > 3 && qh_qh.TRACEpoint == qh_pointid(furthest))
    {
        qh_qh.IStracing = 0;
        qhmem.IStracing = 0;
    }
    return True;
}

// 0x001fceb0
void qh_build_withrestart()
{
    int restart;
    qh_qh.ALLOWrestart = True;
    while (True)
    {
        restart = setjmp(qh_qh.restartexit);
        if (restart)
        {
            zinc_(Zretry);
            wmax_(Wretrymax, qh_qh.JOGGLEmax);
            qh_qh.ERREXITcalled = False;
            qh_qh.STOPcone = True;
        }
        if (!qh_qh.RERUN && qh_qh.JOGGLEmax < REALmax / 2)
        {
            if (qh_qh.build_cnt > qh_JOGGLEmaxretry)
            {
                fprintf(qh_qh.ferr,
                        "\nqhull precision error: %d attempts to construct a convex hull\n        with joggled input.  Increase joggle above "
                        "'QJ%2.2g'\n	or modify qh_JOGGLE... parameters in user.h\n",
                        qh_qh.build_cnt, qh_qh.JOGGLEmax);
                qh_errexit(qh_ERRqhull, nullptr, nullptr);
            }
            if (qh_qh.build_cnt && !restart)
                break;
        }
        else if (qh_qh.build_cnt && qh_qh.build_cnt >= qh_qh.RERUN)
            break;
        qh_qh.STOPcone = False;
        qh_freebuild(True);
        qh_qh.build_cnt++;
        if (!qh_qh.qhull_optionsiz)
            qh_qh.qhull_optionsiz = strlen(qh_qh.qhull_options);
        else
        {
            qh_qh.qhull_options[qh_qh.qhull_optionsiz] = '\0';
            qh_qh.qhull_optionlen = 80;
        }
        qh_option("_run", &qh_qh.build_cnt, nullptr);
        if (qh_qh.build_cnt == qh_qh.RERUN)
        {
            qh_qh.IStracing = qh_qh.TRACElastrun;
            if (qh_qh.TRACEpoint != -1 || qh_qh.TRACEdist < REALmax / 2 || qh_qh.TRACEmerge)
            {
                qh_qh.TRACElevel = (qh_qh.IStracing ? qh_qh.IStracing : 3);
                qh_qh.IStracing = 0;
            }
            qhmem.IStracing = qh_qh.IStracing;
        }
        if (qh_qh.JOGGLEmax < REALmax / 2)
            qh_joggleinput();
        qh_initbuild();
        qh_buildhull();
        if (qh_qh.JOGGLEmax < REALmax / 2 && !qh_qh.MERGING)
            qh_checkconvex(qh_qh.facet_list, qh_ALGORITHMfault);
    }
    qh_qh.ALLOWrestart = False;
}

// 0x001fc920
void qh_buildhull()
{
    facetT* facet;
    pointT* furthest;
    vertexT* vertex;
    int id;
    if (qh_qh.IStracing >= 1)
        fprintf(qh_qh.ferr, "qh_buildhull: start build hull\n");
    for (facet = qh_qh.facet_list; facet && facet->next; facet = facet->next)
    {
        if (facet->visible || facet->newfacet)
        {
            fprintf(qh_qh.ferr, "qhull internal error (qh_buildhull): visible or new facet f%d in facet list\n", facet->id);
            qh_errexit(qh_ERRqhull, facet, nullptr);
        }
    }
    for (vertex = qh_qh.vertex_list; vertex && vertex->next; vertex = vertex->next)
    {
        if (vertex->newlist)
        {
            fprintf(qh_qh.ferr, "qhull internal error (qh_buildhull): new vertex f%d in vertex list\n", vertex->id);
            qh_errprint("ERRONEOUS", nullptr, nullptr, nullptr, vertex);
            qh_errexit(qh_ERRqhull, nullptr, nullptr);
        }
        id = qh_pointid(vertex->point);
        if ((qh_qh.STOPpoint > 0 && id == qh_qh.STOPpoint - 1) || (qh_qh.STOPpoint < 0 && id == -qh_qh.STOPpoint - 1) ||
            (qh_qh.STOPcone > 0 && id == qh_qh.STOPcone - 1))
        {
            if (qh_qh.IStracing >= 1)
                fprintf(qh_qh.ferr, "qh_buildhull: stop point or cone P%d in initial hull\n", id);
            return;
        }
    }
    qh_qh.facet_next = qh_qh.facet_list;
    while ((furthest = qh_nextfurthest(&facet)))
    {
        qh_qh.num_outside--;
        if (!qh_addpoint(furthest, facet, qh_qh.ONLYmax))
            break;
    }
    if (qh_qh.NARROWhull)
        qh_outcoplanar();
    if (qh_qh.num_outside && !furthest)
    {
        fprintf(qh_qh.ferr, "qhull internal error (qh_buildhull): %d outside points were never processed.\n", qh_qh.num_outside);
        qh_errexit(qh_ERRqhull, nullptr, nullptr);
    }
    if (qh_qh.IStracing >= 1)
        fprintf(qh_qh.ferr, "qh_buildhull: completed the hull construction\n");
}

// 0x001fad30
void qh_buildtracing(pointT* furthest, facetT* facet)
{
    realT dist = 0;
    float cpu;
    int total, furthestid;
    time_t timedata;
    struct tm* tp;
    vertexT* vertex;
    qh_qh.old_randomdist = qh_qh.RANDOMdist;
    qh_qh.RANDOMdist = False;
    if (!furthest)
    {
        time(&timedata);
        tp = localtime(&timedata);
        cpu = qh_clock() - qh_qh.hulltime;
        cpu /= qh_SECticks;
        total = zval_(Ztotmerge) - zval_(Zcyclehorizon) + zval_(Zcyclefacettot);
        fprintf(qh_qh.ferr,
                "\nAt %02d:%02d:%02d & %2.5g CPU secs, qhull has created %d facets and merged %d.\n The current hull contains %d facets and %d "
                "vertices.  Last point was p%d\n",
                tp->tm_hour, tp->tm_min, tp->tm_sec, cpu, qh_qh.facet_id - 1, total, qh_qh.num_facets, qh_qh.num_vertices, qh_qh.furthest_id);
        return;
    }
    furthestid = qh_pointid(furthest);
    if (qh_qh.TRACEpoint == furthestid)
    {
        qh_qh.IStracing = qh_qh.TRACElevel;
        qhmem.IStracing = qh_qh.TRACElevel;
    }
    if (qh_qh.REPORTfreq && (qh_qh.facet_id - 1 > qh_qh.lastreport + qh_qh.REPORTfreq))
    {
        qh_qh.lastreport = qh_qh.facet_id - 1;
        time(&timedata);
        tp = localtime(&timedata);
        cpu = qh_clock() - qh_qh.hulltime;
        cpu /= qh_SECticks;
        total = zval_(Ztotmerge) - zval_(Zcyclehorizon) + zval_(Zcyclefacettot);
        zinc_(Zdistio);
        qh_distplane(furthest, facet, &dist);
        fprintf(qh_qh.ferr,
                "\nAt %02d:%02d:%02d & %2.5g CPU secs, qhull has created %d facets and merged %d.\n The current hull contains %d facets and %d "
                "vertices.  There are %d\n outside points.  Next is point p%d (v%d), %2.2g above f%d.\n",
                tp->tm_hour, tp->tm_min, tp->tm_sec, cpu, qh_qh.facet_id - 1, total, qh_qh.num_facets, qh_qh.num_vertices, qh_qh.num_outside + 1,
                furthestid, qh_qh.vertex_id, dist, getid_(facet));
    }
    else if (qh_qh.IStracing >= 1)
    {
        cpu = qh_clock() - qh_qh.hulltime;
        cpu /= qh_SECticks;
        qh_distplane(furthest, facet, &dist);
        fprintf(qh_qh.ferr,
                "qh_addpoint: add p%d (v%d) to hull of %d facets (%2.2g above f%d) and %d outside at %4.4g CPU secs.  Previous was p%d.\n",
                furthestid, qh_qh.vertex_id, qh_qh.num_facets, dist, getid_(facet), qh_qh.num_outside + 1, cpu, qh_qh.furthest_id);
    }
    if (qh_qh.visit_id > (unsigned)INT_MAX)
    {
        qh_qh.visit_id = 0;
        for (facet = qh_qh.facet_list; facet && facet->next; facet = facet->next)
            facet->visitid = qh_qh.visit_id;
    }
    if (qh_qh.vertex_visit > (unsigned)INT_MAX)
    {
        qh_qh.vertex_visit = 0;
        for (vertex = qh_qh.vertex_list; vertex && vertex->next; vertex = vertex->next)
            vertex->visitid = qh_qh.vertex_visit;
    }
    qh_qh.furthest_id = furthestid;
    qh_qh.RANDOMdist = qh_qh.old_randomdist;
}

// 0x001fb050
void qh_errexit2(int exitcode, facetT* facet, facetT* otherfacet)
{
    qh_errprint("ERRONEOUS", facet, otherfacet, nullptr, nullptr);
    qh_errexit(exitcode, nullptr, nullptr);
}

// 0x001fbc20
void qh_findhorizon(pointT* point, facetT* facet, int* goodvisible, int* goodhorizon)
{
    facetT *neighbor, **neighborp, *visible;
    int numhorizon = 0, coplanar = 0;
    realT dist;
    if (qh_qh.IStracing >= 1)
        fprintf(qh_qh.ferr, "qh_findhorizon: find horizon for point p%d facet f%d\n", qh_pointid(point), facet->id);
    *goodvisible = *goodhorizon = 0;
    zinc_(Ztotvisible);
    qh_removefacet(facet);
    qh_appendfacet(facet);
    qh_qh.num_visible = 1;
    if (facet->good)
        (*goodvisible)++;
    qh_qh.visible_list = facet;
    facet->visible = True;
    facet->f.replace = nullptr;
    if (qh_qh.IStracing >= 4)
        qh_errprint("visible", facet, nullptr, nullptr, nullptr);
    qh_qh.visit_id++;
    for (visible = qh_qh.visible_list; visible && visible->visible; visible = visible->next)
    {
        visible->visitid = qh_qh.visit_id;
        for (neighborp = qh_setelems<facetT>(visible->neighbors); (neighbor = *neighborp++);)
        {
            if (neighbor->visitid == qh_qh.visit_id)
                continue;
            neighbor->visitid = qh_qh.visit_id;
            zinc_(Znumvisibility);
            qh_distplane(point, neighbor, &dist);
            if (dist > qh_qh.MINvisible)
            {
                zinc_(Ztotvisible);
                qh_removefacet(neighbor);
                qh_appendfacet(neighbor);
                neighbor->visible = True;
                neighbor->f.replace = nullptr;
                qh_qh.num_visible++;
                if (neighbor->good)
                    (*goodvisible)++;
                if (qh_qh.IStracing >= 4)
                    qh_errprint("visible", neighbor, nullptr, nullptr, nullptr);
            }
            else
            {
                if (dist > -qh_qh.MAXcoplanar)
                {
                    neighbor->coplanar = True;
                    zinc_(Zcoplanarhorizon);
                    qh_precision("coplanar horizon");
                    coplanar++;
                    if (qh_qh.MERGING)
                    {
                        if (dist > 0)
                        {
                            maximize_(qh_qh.max_outside, dist);
                            maximize_(qh_qh.max_vertex, dist);
                            maximize_(neighbor->maxoutside, dist);
                        }
                        else
                            minimize_(qh_qh.min_vertex, dist);
                    }
                    if (qh_qh.IStracing >= 2)
                        fprintf(qh_qh.ferr, "qh_findhorizon: point p%d is coplanar to horizon f%d, dist=%2.7g < qh MINvisible (%2.7g)\n",
                                qh_pointid(point), neighbor->id, dist, qh_qh.MINvisible);
                }
                else
                    neighbor->coplanar = False;
                zinc_(Ztothorizon);
                numhorizon++;
                if (neighbor->good)
                    (*goodhorizon)++;
                if (qh_qh.IStracing >= 4)
                    qh_errprint("horizon", neighbor, nullptr, nullptr, nullptr);
            }
        }
    }
    if (!numhorizon)
    {
        qh_precision("empty horizon");
        fprintf(qh_qh.ferr, "qhull precision error (qh_findhorizon): empty horizon\nPoint p%d was above all facets.\n", qh_pointid(point));
        qh_printfacetlist(qh_qh.facet_list, nullptr, True);
        qh_errexit(qh_ERRprec, nullptr, nullptr);
    }
    if (qh_qh.IStracing >= 1)
        fprintf(qh_qh.ferr, "qh_findhorizon: %d horizon facets (good %d), %d visible (good %d), %d coplanar\n", numhorizon, *goodhorizon,
                qh_qh.num_visible, *goodvisible, coplanar);
    if (qh_qh.IStracing >= 4 && qh_qh.num_facets < 50)
        qh_printlists();
}

// 0x001fb080
pointT* qh_nextfurthest(facetT** visible)
{
    facetT* facet;
    int size, index;
    realT randr, dist;
    pointT* furthest;
    while ((facet = qh_qh.facet_next) != qh_qh.facet_tail)
    {
        if (!facet->outsideset)
        {
            qh_qh.facet_next = facet->next;
            continue;
        }
        size = SETreturnsize_(facet->outsideset);
        if (!size)
        {
            qh_setfree(&facet->outsideset);
            qh_qh.facet_next = facet->next;
            continue;
        }
        if (qh_qh.NARROWhull)
        {
            if (facet->notfurthest)
                qh_furthestout(facet);
            furthest = (pointT*)qh_setlast(facet->outsideset);
            dist = facet->furthestdist;
            if (dist < qh_qh.MINoutside)
            {
                qh_qh.facet_next = facet->next;
                continue;
            }
        }
        if (!qh_qh.RANDOMoutside && !qh_qh.VIRTUALmemory)
        {
            if (qh_qh.PICKfurthest)
            {
                qh_furthestnext();
                facet = qh_qh.facet_next;
            }
            *visible = facet;
            return ((pointT*)qh_setdellast(facet->outsideset));
        }
        if (qh_qh.RANDOMoutside)
        {
            randr = qh_rand();
            randr = randr / (qh_RANDOMmax + 1);
            index = (int)floor(qh_qh.num_outside * randr);
            for (facet = qh_qh.facet_next; facet && facet->next; facet = facet->next)
            {
                if (facet->outsideset)
                {
                    size = SETreturnsize_(facet->outsideset);
                    if (!size)
                        qh_setfree(&facet->outsideset);
                    else if (size > index)
                    {
                        *visible = facet;
                        return ((pointT*)qh_setdelnth(facet->outsideset, index));
                    }
                    else
                        index -= size;
                }
            }
            fprintf(qh_qh.ferr, "qhull internal error (qh_nextfurthest): num_outside %d incorrect or random %2.2g >= 1.0\n", qh_qh.num_outside,
                    randr);
            qh_errexit(qh_ERRqhull, nullptr, nullptr);
        }
        else
        {
            facet = qh_qh.facet_tail->previous;
            if (!(furthest = (pointT*)qh_setdellast(facet->outsideset)))
            {
                if (facet->outsideset)
                    qh_setfree(&facet->outsideset);
                qh_removefacet(facet);
                qh_prependfacet(facet, &qh_qh.facet_list);
                continue;
            }
            *visible = facet;
            return furthest;
        }
    }
    return nullptr;
}

// 0x001fcb10
void qh_partitionall(setT* vertices, pointT* points, int numpoints)
{
    setT* pointset;
    vertexT *vertex, **vertexp;
    pointT *point, **pointp, *bestpoint;
    int size, point_i, point_n, point_end, remaining, i, id;
    facetT* facet;
    realT bestdist = -REALmax, dist, distoutside;
    if (qh_qh.IStracing >= 1)
        fprintf(qh_qh.ferr, "qh_partitionall: partition all points into outside sets\n");
    pointset = qh_settemp(numpoints);
    qh_qh.num_outside = 0;
    pointp = reinterpret_cast<pointT**>(&(pointset)->e[0].p);
    for (i = numpoints, point = points; i--; point += qh_qh.hull_dim)
        *(pointp++) = point;
    qh_settruncate(pointset, numpoints);
    for (vertexp = qh_setelems<vertexT>(vertices); (vertex = *vertexp++);)
    {
        if ((id = qh_pointid(vertex->point)) >= 0)
            (pointset)->e[id].p = nullptr;
    }
    id = qh_pointid(qh_qh.GOODpointp);
    if (id >= 0 && qh_qh.STOPcone - 1 != id && -qh_qh.STOPpoint - 1 != id)
        (pointset)->e[id].p = nullptr;
    if (qh_qh.GOODvertexp && qh_qh.ONLYgood && !qh_qh.MERGING)
    {
        if ((id = qh_pointid(qh_qh.GOODvertexp)) >= 0)
            (pointset)->e[id].p = nullptr;
    }
    if (!qh_qh.BESToutside)
    {
        if (qh_qh.MERGING)
            distoutside = qh_DISToutside();
        else
            distoutside = qh_qh.MINoutside;
        zval_(Ztotpartition) = qh_qh.num_points - qh_qh.hull_dim - 1;
        remaining = qh_qh.num_facets;
        point_end = numpoints;
        for (facet = qh_qh.facet_list; facet && facet->next; facet = facet->next)
        {
            size = point_end / (remaining--) + 100;
            facet->outsideset = qh_setnew(size);
            bestpoint = nullptr;
            point_end = 0;
            if ((point = nullptr, pointset))
                for (point_i = 0, point = static_cast<pointT*>((pointset)->e[0].p), point_n = qh_setsize(pointset); point_i < point_n;
                     point = static_cast<pointT*>((pointset)->e[++point_i].p))
                {
                    if (point)
                    {
                        zinc_(Zpartitionall);
                        qh_distplane(point, facet, &dist);
                        if (dist < distoutside)
                            (pointset)->e[point_end++].p = point;
                        else
                        {
                            qh_qh.num_outside++;
                            if (!bestpoint)
                            {
                                bestpoint = point;
                                bestdist = dist;
                            }
                            else if (dist > bestdist)
                            {
                                qh_setappend(&facet->outsideset, bestpoint);
                                bestpoint = point;
                                bestdist = dist;
                            }
                            else
                                qh_setappend(&facet->outsideset, point);
                        }
                    }
                }
            if (bestpoint)
            {
                qh_setappend(&facet->outsideset, bestpoint);
                facet->furthestdist = bestdist;
            }
            else
                qh_setfree(&facet->outsideset);
            qh_settruncate(pointset, point_end);
        }
    }
    if (qh_qh.BESToutside || qh_qh.MERGING || qh_qh.KEEPcoplanar || qh_qh.KEEPinside)
    {
        qh_qh.findbestnew = True;
        if ((point = nullptr, pointset))
            for (point_i = 0, point = static_cast<pointT*>((pointset)->e[0].p), point_n = qh_setsize(pointset); point_i < point_n;
                 point = static_cast<pointT*>((pointset)->e[++point_i].p))
            {
                if (point)
                    qh_partitionpoint(point, qh_qh.facet_list);
            }
        qh_qh.findbestnew = False;
    }
    zadd_(Zpartitionall, zval_(Zpartition));
    zval_(Zpartition) = 0;
    qh_settempfree(&pointset);
    if (qh_qh.IStracing >= 4)
        qh_printfacetlist(qh_qh.facet_list, nullptr, True);
}

// 0x001fb290
void qh_partitioncoplanar(pointT* point, facetT* facet, realT* dist)
{
    facetT* bestfacet;
    pointT* oldfurthest;
    realT bestdist, dist2;
    int numpart = 0;
    boolT isoutside, istrace = False;
    qh_qh.WAScoplanar = True;
    if (!dist)
    {
        if (qh_qh.findbestnew)
            bestfacet = qh_findbestnew(point, facet, &bestdist, nullptr, &numpart);
        else
            bestfacet = qh_findbest(point, facet, qh_ALL, False, !qh_NOupper, &bestdist, &isoutside, &numpart);
        zinc_(Ztotpartcoplanar);
        zadd_(Zpartcoplanar, numpart);
        if (!qh_qh.KEEPinside)
        {
            if (qh_qh.KEEPnearinside)
            {
                if (bestdist < -qh_qh.NEARinside)
                {
                    zinc_(Zcoplanarinside);
                    return;
                }
            }
            else if (bestdist < -qh_qh.MAXcoplanar)
            {
                zinc_(Zcoplanarinside);
                return;
            }
        }
    }
    else
    {
        bestfacet = facet;
        bestdist = *dist;
    }
    if (qh_qh.KEEPcoplanar + qh_qh.KEEPinside + qh_qh.KEEPnearinside)
    {
        oldfurthest = (pointT*)qh_setlast(bestfacet->coplanarset);
        if (oldfurthest)
        {
            zinc_(Zcomputefurthest);
            qh_distplane(oldfurthest, bestfacet, &dist2);
        }
        if (!oldfurthest || dist2 < bestdist)
        {
            qh_setappend(&bestfacet->coplanarset, point);
            if (bestdist > qh_qh.max_outside)
            {
                qh_qh.max_outside = bestdist;
                if (bestdist > qh_qh.TRACEdist)
                    istrace = True;
            }
        }
        else
            qh_setappend2ndlast(&bestfacet->coplanarset, point);
    }
    else
    {
        if (bestdist > qh_qh.max_outside)
        {
            qh_qh.max_outside = bestdist;
            if (bestdist > qh_qh.TRACEdist)
                istrace = True;
        }
    }
    if (istrace)
    {
        fprintf(qh_qh.ferr, "qh_partitioncoplanar: ====== p%d increases max_outside to %2.2g of f%d last p%d\n", qh_pointid(point), bestdist,
                bestfacet->id, qh_qh.furthest_id);
        qh_errprint("DISTANT", bestfacet, nullptr, nullptr, nullptr);
    }
    if (qh_qh.IStracing >= 4)
        fprintf(qh_qh.ferr, "qh_partitioncoplanar: point p%d is coplanar with facet f%d (or inside) dist %2.2g\n", qh_pointid(point), bestfacet->id,
                bestdist);
}

// 0x001fc020
void qh_partitionpoint(pointT* point, facetT* facet)
{
    realT bestdist;
    boolT isoutside;
    facetT* bestfacet;
    int numpart;
    if (qh_qh.findbestnew)
        bestfacet = qh_findbestnew(point, facet, &bestdist, &isoutside, &numpart);
    else
        bestfacet = qh_findbest(point, facet, qh_qh.BESToutside, True, !qh_NOupper, &bestdist, &isoutside, &numpart);
    zinc_(Ztotpartition);
    zadd_(Zpartition, numpart);
    if (qh_qh.NARROWhull)
    {
        if (qh_qh.DELAUNAY && !isoutside && bestdist >= -qh_qh.MAXcoplanar)
            qh_precision("nearly incident point (narrow hull)");
        if (qh_qh.KEEPnearinside)
        {
            if (bestdist >= -qh_qh.NEARinside)
                isoutside = True;
        }
        else if (bestdist >= -qh_qh.MAXcoplanar)
            isoutside = True;
    }
    if (isoutside)
    {
        if (!bestfacet->outsideset || !qh_setlast(bestfacet->outsideset))
        {
            qh_setappend(&(bestfacet->outsideset), point);
            if (!bestfacet->newfacet)
            {
                qh_removefacet(bestfacet);
                qh_appendfacet(bestfacet);
            }
            bestfacet->furthestdist = bestdist;
        }
        else
        {
            if (bestfacet->furthestdist < bestdist)
            {
                qh_setappend(&(bestfacet->outsideset), point);
                bestfacet->furthestdist = bestdist;
            }
            else
                qh_setappend2ndlast(&(bestfacet->outsideset), point);
        }
        qh_qh.num_outside++;
        if (qh_qh.IStracing >= 4)
            fprintf(qh_qh.ferr, "qh_partitionpoint: point p%d is outside facet f%d\n", qh_pointid(point), bestfacet->id);
    }
    else if (bestdist >= -qh_qh.MAXcoplanar)
    {
        zinc_(Zcoplanarpart);
        if (qh_qh.DELAUNAY)
            qh_precision("nearly incident point");
        if (qh_qh.KEEPcoplanar + qh_qh.KEEPnearinside || bestdist > qh_qh.max_outside)
            qh_partitioncoplanar(point, bestfacet, &bestdist);
    }
    else if (qh_qh.KEEPnearinside && bestdist > -qh_qh.NEARinside)
    {
        zinc_(Zpartnear);
        qh_partitioncoplanar(point, bestfacet, &bestdist);
    }
    else
    {
        zinc_(Zpartinside);
        if (qh_qh.IStracing >= 4)
            fprintf(qh_qh.ferr, "qh_partitionpoint: point p%d is inside all facets, closest to f%d dist %2.2g\n", qh_pointid(point), bestfacet->id,
                    bestdist);
        if (qh_qh.KEEPinside)
            qh_partitioncoplanar(point, bestfacet, &bestdist);
    }
}

// 0x001fc2c0
void qh_partitionvisible(boolT allpoints, int* numoutside)
{
    facetT *visible, *newfacet;
    pointT *point, **pointp;
    int coplanar = 0, size;
    unsigned count;
    vertexT *vertex, **vertexp;
    if (qh_qh.ONLYmax)
        maximize_(qh_qh.MINoutside, qh_qh.max_vertex);
    *numoutside = 0;
    for (visible = qh_qh.visible_list; visible && visible->visible; visible = visible->next)
    {
        if (!visible->outsideset && !visible->coplanarset)
            continue;
        newfacet = visible->f.replace;
        count = 0;
        while (newfacet && newfacet->visible)
        {
            newfacet = newfacet->f.replace;
            if (count++ > qh_qh.facet_id)
                qh_infiniteloop(visible);
        }
        if (!newfacet)
            newfacet = qh_qh.newfacet_list;
        if (visible->outsideset)
        {
            size = qh_setsize(visible->outsideset);
            *numoutside += size;
            qh_qh.num_outside -= size;
            for (pointp = qh_setelems<pointT>(visible->outsideset); (point = *pointp++);)
                qh_partitionpoint(point, newfacet);
        }
        if (visible->coplanarset && (qh_qh.KEEPcoplanar + qh_qh.KEEPinside + qh_qh.KEEPnearinside))
        {
            size = qh_setsize(visible->coplanarset);
            coplanar += size;
            for (pointp = qh_setelems<pointT>(visible->coplanarset); (point = *pointp++);)
            {
                if (allpoints)
                    qh_partitionpoint(point, newfacet);
                else
                    qh_partitioncoplanar(point, newfacet, nullptr);
            }
        }
    }
    for (vertexp = qh_setelems<vertexT>(qh_qh.del_vertices); (vertex = *vertexp++);)
    {
        if (vertex->point)
        {
            if (allpoints)
                qh_partitionpoint(vertex->point, qh_qh.newfacet_list);
            else
                qh_partitioncoplanar(vertex->point, qh_qh.newfacet_list, nullptr);
        }
    }
    if (qh_qh.IStracing >= 1)
        fprintf(qh_qh.ferr, "qh_partitionvisible: partitioned %d points from outsidesets and %d points from coplanarsets\n", *numoutside, coplanar);
}

// 0x001fb4a0
void qh_precision(const char* reason)
{
    if (qh_qh.ALLOWrestart && !qh_qh.PREmerge && !qh_qh.MERGEexact)
    {
        if (qh_qh.JOGGLEmax < REALmax / 2)
        {
            if (qh_qh.IStracing)
                fprintf(qh_qh.ferr, "qh_precision: qhull restart because of %s\n", reason);
            longjmp(qh_qh.restartexit, qh_ERRprec);
        }
    }
}

// 0x001fb500
void qh_printsummary(FILE* fp)
{
    realT ratio, outerplane, innerplane;
    float cpu;
    int size, id, nummerged, numvertices, numcoplanars = 0;
    facetT* facet;
    const char* s;
    size = qh_qh.num_points + qh_setsize(qh_qh.other_points);
    numvertices = qh_qh.num_vertices - qh_setsize(qh_qh.del_vertices);
    id = qh_pointid(qh_qh.GOODpointp);
    for (facet = qh_qh.facet_list; facet && facet->next; facet = facet->next)
    {
        if (facet->coplanarset)
            numcoplanars += qh_setsize(facet->coplanarset);
    }
    if (id >= 0 && qh_qh.STOPcone - 1 != id && -qh_qh.STOPpoint - 1 != id)
        size--;
    if (qh_qh.STOPcone || qh_qh.STOPpoint)
        fprintf(fp, "\nAt a premature exit due to 'TVn', 'TCn', or precision error.");
    nummerged = zval_(Ztotmerge) - zval_(Zcyclehorizon) + zval_(Zcyclefacettot);
    if (qh_qh.VORONOI)
    {
        if (qh_qh.UPPERdelaunay)
            fprintf(fp, "\nFurthest-site Voronoi vertices by the convex hull of %d points in %d-d:\n\n", size, qh_qh.hull_dim);
        else
            fprintf(fp, "\nVoronoi diagram by the convex hull of %d points in %d-d:\n\n", size, qh_qh.hull_dim);
        fprintf(fp, "  Number of Voronoi regions%s: %d\n", qh_qh.ATinfinity ? " and at-infinity" : "", numvertices);
        if (numcoplanars)
            fprintf(fp, "  Number of nearly incident points: %d\n", numcoplanars);
        else if (size > numvertices)
            fprintf(fp, "  Total number of nearly incident points: %d\n", size - numvertices);
        fprintf(fp, "  Number of Voronoi vertices: %d\n", qh_qh.num_good);
        fprintf(fp, "  Number of facets in hull: %d\n", qh_qh.num_facets - qh_qh.num_visible);
    }
    else if (qh_qh.DELAUNAY)
    {
        if (qh_qh.UPPERdelaunay)
            fprintf(fp, "\nFurthest-site Delaunay triangulation by the convex hull of %d points in %d-d:\n\n", size, qh_qh.hull_dim);
        else
            fprintf(fp, "\nDelaunay triangulation by the convex hull of %d points in %d-d:\n\n", size, qh_qh.hull_dim);
        fprintf(fp, "  Number of input sites%s: %d\n", qh_qh.ATinfinity ? " and at-infinity" : "", numvertices);
        if (numcoplanars)
            fprintf(fp, "  Number of nearly incident points: %d\n", numcoplanars);
        else if (size > numvertices)
            fprintf(fp, "  Total number of nearly incident points: %d\n", size - numvertices);
        fprintf(fp, "  Number of Delaunay facets: %d\n", qh_qh.num_good);
        fprintf(fp, "  Number of facets in hull: %d\n", qh_qh.num_facets - qh_qh.num_visible);
    }
    else if (qh_qh.HALFspace)
    {
        fprintf(fp, "\nHalfspace intersection by the convex hull of %d points in %d-d:\n\n", size, qh_qh.hull_dim);
        fprintf(fp, "  Number of nonredundant halfspaces: %d\n", numvertices);
        if (numcoplanars)
        {
            if (qh_qh.KEEPinside && qh_qh.KEEPcoplanar)
                s = "similar and redundant";
            else if (qh_qh.KEEPinside)
                s = "redundant";
            else
                s = "similar";
            fprintf(fp, "  Number of %s halfspaces: %d\n", s, numcoplanars);
        }
        fprintf(fp, "  Number of intersection points: %d\n", qh_qh.num_facets - qh_qh.num_visible);
        if (qh_qh.num_good)
            fprintf(fp, "  Number of 'good' intersections: %d\n", qh_qh.num_good);
    }
    else
    {
        fprintf(fp, "\nConvex hull of %d points in %d-d:\n\n", size, qh_qh.hull_dim);
        fprintf(fp, "  Number of vertices: %d\n", numvertices);
        if (numcoplanars)
        {
            if (qh_qh.KEEPinside && qh_qh.KEEPcoplanar)
                s = "coplanar and interior";
            else if (qh_qh.KEEPinside)
                s = "interior";
            else
                s = "coplanar";
            fprintf(fp, "  Number of %s points: %d\n", s, numcoplanars);
        }
        fprintf(fp, "  Number of facets: %d\n", qh_qh.num_facets - qh_qh.num_visible);
        if (qh_qh.num_good)
            fprintf(fp, "  Number of 'good' facets: %d\n", qh_qh.num_good);
    }
    fprintf(fp, "\nStatistics for: %s | %s", qh_qh.rbox_command, qh_qh.qhull_command);
    if (qh_qh.ROTATErandom != INT_MIN)
        fprintf(fp, " QR%d\n\n", qh_qh.ROTATErandom);
    else
        fprintf(fp, "\n\n");
    fprintf(fp, "  Number of points processed: %d\n", zval_(Zprocessed));
    fprintf(fp, "  Number of hyperplanes created: %d\n", zval_(Zsetplane));
    fprintf(fp, "  Number of distance tests for qhull: %d\n",
            zval_(Zpartition) + zval_(Zpartitionall) + zval_(Znumvisibility) + zval_(Zpartcoplanar));
    if (nummerged)
    {
        fprintf(fp, "  Number of merged facets: %d\n", nummerged);
        fprintf(fp, "  Number of distance tests for merging: %d\n",
                zval_(Zbestdist) + zval_(Zcentrumtests) + zval_(Zdistconvex) + zval_(Zdistcheck) + zval_(Zdistzero));
    }
    if (!qh_qh.RANDOMoutside && qh_qh.QHULLfinished)
    {
        cpu = qh_qh.hulltime;
        cpu /= qh_SECticks;
        wval_(Wcpu) = cpu;
        fprintf(fp, "  CPU seconds to compute hull (after input): %2.4g\n", cpu);
    }
    if (qh_qh.RERUN)
    {
        if (!qh_qh.PREmerge && !qh_qh.MERGEexact)
            fprintf(fp, "  Percentage of runs with precision errors: %4.1f\n", zval_(Zretry) * 100.0 / qh_qh.build_cnt);
    }
    else if (qh_qh.JOGGLEmax < REALmax / 2)
    {
        if (zval_(Zretry))
            fprintf(fp, "  After %d retries, input joggled by: %2.2g\n", zval_(Zretry), qh_qh.JOGGLEmax);
        else
            fprintf(fp, "  Input joggled by: %2.2g\n", qh_qh.JOGGLEmax);
    }
    if (qh_qh.totarea != 0.0)
        fprintf(fp, "  %s facet area:   %2.8g\n", zval_(Ztotmerge) ? "Approximate" : "Total", qh_qh.totarea);
    if (qh_qh.totvol != 0.0)
        fprintf(fp, "  %s volume:       %2.8g\n", zval_(Ztotmerge) ? "Approximate" : "Total", qh_qh.totvol);
    if (qh_qh.MERGING)
    {
        qh_outerinner(nullptr, &outerplane, &innerplane);
        if (outerplane > 2 * qh_qh.DISTround)
        {
            fprintf(fp, "  Maximum distance of %spoint above facet: %2.2g", (qh_qh.QHULLfinished ? "" : "merged "), outerplane);
            ratio = outerplane / (qh_qh.ONEmerge + qh_qh.DISTround);
            if (ratio > 0.05 && qh_qh.ONEmerge > qh_qh.MINoutside && qh_qh.JOGGLEmax > REALmax / 2)
                fprintf(fp, " (%.1fx)\n", ratio);
            else
                fprintf(fp, "\n");
        }
        if (innerplane < -2 * qh_qh.DISTround)
        {
            fprintf(fp, "  Maximum distance of %svertex below facet: %2.2g", (qh_qh.QHULLfinished ? "" : "merged "), innerplane);
            ratio = -innerplane / (qh_qh.ONEmerge + qh_qh.DISTround);
            if (ratio > 0.05 && qh_qh.JOGGLEmax > REALmax / 2)
                fprintf(fp, " (%.1fx)\n", ratio);
            else
                fprintf(fp, "\n");
        }
    }
    fprintf(fp, "\n");
}
