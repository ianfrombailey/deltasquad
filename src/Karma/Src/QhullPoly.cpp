// qhull's polyhedron routines (poly.c)

#include <cstdint>
#include <cstring>

#include "Qhull.h"

// 0x001ec170. appends the facet before the sentinel at the end of the facet list.
void qh_appendfacet(facetT* facet)
{
    facetT* tail = qh_qh.facet_tail;
    if (tail == qh_qh.newfacet_list)
        qh_qh.newfacet_list = facet;
    if (tail == qh_qh.facet_next)
        qh_qh.facet_next = facet;
    facet->previous = tail->previous;
    facet->next = tail;
    if (tail->previous)
        tail->previous->next = facet;
    else
        qh_qh.facet_list = facet;
    tail->previous = facet;
    qh_qh.num_facets++;
    if (qh_qh.IStracing >= 4)
        fprintf(qh_qh.ferr, "qh_appendfacet: append f%d to facet_list\n", facet->id);
}

// 0x001ec1f0. appends the vertex before the sentinel at the end of the vertex list.
void qh_appendvertex(vertexT* vertex)
{
    vertexT* tail = qh_qh.vertex_tail;
    if (tail == qh_qh.newvertex_list)
        qh_qh.newvertex_list = vertex;
    vertex->newlist = True;
    vertex->previous = tail->previous;
    vertex->next = tail;
    if (tail->previous)
        tail->previous->next = vertex;
    else
        qh_qh.vertex_list = vertex;
    tail->previous = vertex;
    qh_qh.num_vertices++;
    if (qh_qh.IStracing >= 4)
        fprintf(qh_qh.ferr, "qh_appendvertex: append v%d to vertex_list\n", vertex->id);
}

// 0x001ec260. drops the visible facets' interior ridges and links the horizon facets to the new facets.
void qh_attachnewfacets()
{
    qh_qh.NEWfacets = True;
    if (qh_qh.IStracing >= 3)
        fprintf(qh_qh.ferr, "qh_attachnewfacets: delete interior ridges\n");
    qh_qh.visit_id++;
    for (facetT* visible = qh_qh.visible_list; visible && visible->visible; visible = visible->next)
    {
        visible->visitid = qh_qh.visit_id;
        if (visible->ridges)
        {
            for (ridgeT **ridgep = qh_setelems<ridgeT>(visible->ridges), *ridge; (ridge = *ridgep++);)
            {
                facetT* neighbor = otherfacet_(ridge, visible);
                if (neighbor->visitid == qh_qh.visit_id || (!neighbor->visible && neighbor->simplicial))
                {
                    if (!neighbor->visible)
                        qh_setdel(neighbor->ridges, ridge);
                    qh_setfree(&ridge->vertices);
                    qh_memfree(ridge, sizeof(ridgeT));
                }
            }
            visible->ridges->e[0].p = nullptr;
        }
        visible->neighbors->e[0].p = nullptr;
    }
    if (qh_qh.IStracing >= 1)
        fprintf(qh_qh.ferr, "qh_attachnewfacets: attach horizon facets to new facets\n");
    for (facetT* newfacet = qh_qh.newfacet_list; newfacet && newfacet->next; newfacet = newfacet->next)
    {
        facetT* horizon = SETfirst_<facetT>(newfacet->neighbors);
        if (horizon->simplicial)
        {
            // the visible neighbor sharing the new facet's other vertices
            facetT* visible = nullptr;
            for (facetT **neighborp = qh_setelems<facetT>(horizon->neighbors), *neighbor; (neighbor = *neighborp++);)
            {
                if (neighbor->visible)
                {
                    if (visible)
                    {
                        const int neighborindex = static_cast<int>(neighborp - reinterpret_cast<facetT**>(&horizon->neighbors->e[1].p));
                        if (qh_setequal_skip(newfacet->vertices, 0, horizon->vertices, neighborindex))
                        {
                            visible = neighbor;
                            break;
                        }
                    }
                    else
                    {
                        visible = neighbor;
                    }
                }
            }
            if (visible)
            {
                visible->f.replace = newfacet;
                qh_setreplace(horizon->neighbors, visible, newfacet);
            }
            else
            {
                fprintf(qh_qh.ferr, "qhull internal error (qh_attachnewfacets): couldn't find visible facet for horizon f%d of newfacet f%d\n",
                        horizon->id, newfacet->id);
                qh_errexit2(qh_ERRqhull, horizon, newfacet);
            }
        }
        else
        {
            for (facetT **neighborp = qh_setelems<facetT>(horizon->neighbors), *neighbor; (neighbor = *neighborp++);)
            {
                if (neighbor->visible)
                {
                    neighbor->f.replace = newfacet;
                    qh_setdelnth(horizon->neighbors, static_cast<int>(neighborp - reinterpret_cast<facetT**>(&horizon->neighbors->e[1].p)));
                    neighborp--;
                }
            }
            qh_setappend(&horizon->neighbors, newfacet);
            ridgeT* ridge = SETfirst_<ridgeT>(newfacet->ridges);
            if (ridge->top == horizon)
                ridge->bottom = newfacet;
            else
                ridge->top = newfacet;
        }
    }
    if (qh_qh.PRINTstatistics)
    {
        for (facetT* visible = qh_qh.visible_list; visible && visible->visible; visible = visible->next)
        {
            if (!visible->f.replace)
                zinc_(Zinsidevisible);
        }
    }
}

// 0x001ec4e0. whether the interior point is below the facet; a flipped facet may restart qhull.
boolT qh_checkflipped(facetT* facet, realT* distp, boolT allerror)
{
    if (facet->flipped && !distp)
        return False;
    zinc_(Zdistcheck);
    realT dist;
    qh_distplane(qh_qh.interior_point, facet, &dist);
    if (distp)
        *distp = dist;
    if ((allerror && dist > -qh_qh.DISTround) || (!allerror && dist >= 0.f))
    {
        facet->flipped = True;
        zinc_(Zflippedfacets);
        if (qh_qh.IStracing)
            fprintf(qh_qh.ferr, "qh_checkflipped: facet f%d is flipped, distance= %6.12g during p%d\n", facet->id, dist, qh_qh.furthest_id);
        qh_precision("flipped facet");
        return False;
    }
    return True;
}

// 0x001ecf20
void qh_delfacet(facetT* facet)
{
    if (qh_qh.IStracing >= 5)
        fprintf(qh_qh.ferr, "qh_delfacet: delete f%d\n", facet->id);
    if (facet == qh_qh.tracefacet)
        qh_qh.tracefacet = nullptr;
    if (facet == qh_qh.GOODclosest)
        qh_qh.GOODclosest = nullptr;
    qh_removefacet(facet);
    if (facet->normal)
        qh_memfree_(facet->normal, qh_qh.normal_size);
    if (facet->center)
        qh_memfree_(facet->center, qh_qh.CENTERtype == qh_ASvoronoi ? qh_qh.center_size : qh_qh.normal_size);
    qh_setfree(&facet->neighbors);
    if (facet->ridges)
        qh_setfree(&facet->ridges);
    qh_setfree(&facet->vertices);
    if (facet->outsideset)
        qh_setfree(&facet->outsideset);
    if (facet->coplanarset)
        qh_setfree(&facet->coplanarset);
    qh_memfree_(facet, sizeof(facetT));
}

// 0x001ed070. deletes the visible facets and the vertices on qh.del_vertices.
void qh_deletevisible()
{
    int numvisible = 0;
    const int numdel = qh_setsize(qh_qh.del_vertices);
    if (qh_qh.IStracing >= 1)
        fprintf(qh_qh.ferr, "qh_deletevisible: delete %d visible facets and %d vertices\n", qh_qh.num_visible, numdel);
    facetT* nextfacet;
    for (facetT* visible = qh_qh.visible_list; visible && visible->visible; visible = nextfacet)
    {
        nextfacet = visible->next;
        numvisible++;
        qh_delfacet(visible);
    }
    if (numvisible != qh_qh.num_visible)
    {
        fprintf(qh_qh.ferr, "qhull internal error (qh_deletevisible): qh num_visible %d is not number of visible facets %d\n", qh_qh.num_visible,
                numvisible);
        qh_errexit(qh_ERRqhull, nullptr, nullptr);
    }
    qh_qh.num_visible = 0;
    zadd_(Zvisfacettot, numvisible);
    zmax_(Zvisfacetmax, numvisible);
    zadd_(Zdelvertextot, numdel);
    zmax_(Zdelvertexmax, numdel);
    for (vertexT **vertexp = qh_setelems<vertexT>(qh_qh.del_vertices), *vertex; (vertex = *vertexp++);)
        qh_delvertex(vertex);
    qh_settruncate(qh_qh.del_vertices, 0);
}

// 0x001ec5b0. the vertices two simplicial neighbors share, with prepend empty slots; skipA and skipB get each one's index in
// the other's neighbors.
setT* qh_facetintersect(facetT* facetA, facetT* facetB, int* skipA, int* skipB, int prepend)
{
    const int dim = qh_qh.hull_dim;
    facetT** neighborsA = reinterpret_cast<facetT**>(&facetA->neighbors->e[0].p);
    facetT** neighborsB = reinterpret_cast<facetT**>(&facetB->neighbors->e[0].p);
    int i = 0;
    int j = 0;
    if (facetB == *neighborsA++)
        *skipA = 0;
    else if (facetB == *neighborsA++)
        *skipA = 1;
    else if (facetB == *neighborsA++)
        *skipA = 2;
    else
    {
        for (i = 3; i < dim; i++)
        {
            if (facetB == *neighborsA++)
            {
                *skipA = i;
                break;
            }
        }
    }
    if (facetA == *neighborsB++)
        *skipB = 0;
    else if (facetA == *neighborsB++)
        *skipB = 1;
    else if (facetA == *neighborsB++)
        *skipB = 2;
    else
    {
        for (j = 3; j < dim; j++)
        {
            if (facetA == *neighborsB++)
            {
                *skipB = j;
                break;
            }
        }
    }
    if (i >= dim || j >= dim)
    {
        fprintf(qh_qh.ferr, "qhull internal error (qh_facetintersect): f%d or f%d not in others neighbors\n", facetA->id, facetB->id);
        qh_errexit2(qh_ERRqhull, facetA, facetB);
    }
    setT* intersect = qh_setnew_delnthsorted(facetA->vertices, qh_qh.hull_dim, *skipA, prepend);
    if (qh_qh.IStracing >= 4)
        fprintf(qh_qh.ferr, "qh_facetintersect: f%d skip %d matches f%d skip %d\n", facetA->id, *skipA, facetB->id, *skipB);
    return intersect;
}

// 0x001ec730. a hash of the set's elements from firstindex, less skipelem. the xbox hashes the 32-bit addresses; the
// port hashes their low 32 bits.
unsigned qh_gethash(int hashsize, setT* set, int size, int firstindex, void* skipelem)
{
    void** elemp = &set->e[firstindex].p;
    auto value = [](void* p) { return static_cast<unsigned>(reinterpret_cast<uintptr_t>(p)); };
    const unsigned skip = value(skipelem);
    unsigned hash;
    switch (size - firstindex)
    {
    case 1:
        hash = value(elemp[0]) - skip;
        break;
    case 2:
        hash = value(elemp[0]) + value(elemp[1]) - skip;
        break;
    case 3:
        hash = value(elemp[0]) + value(elemp[1]) + value(elemp[2]) - skip;
        break;
    case 4:
        hash = value(elemp[0]) + value(elemp[1]) + value(elemp[2]) + value(elemp[3]) - skip;
        break;
    case 5:
        hash = value(elemp[0]) + value(elemp[1]) + value(elemp[2]) + value(elemp[3]) + value(elemp[4]) - skip;
        break;
    case 6:
        hash = value(elemp[0]) + value(elemp[1]) + value(elemp[2]) + value(elemp[3]) + value(elemp[4]) + value(elemp[5]) - skip;
        break;
    default:
    {
        hash = 0;
        int i = 3;
        do
        {
            const unsigned elem = value(*elemp++);
            if (elem != skip)
            {
                hash ^= (elem << i) + (elem >> (32 - i));
                i += 3;
                if (i >= 32)
                    i -= 32;
            }
        } while (*elemp);
        break;
    }
    }
    return hash % static_cast<unsigned>(hashsize);
}

// 0x001ed180. a new facet on the vertices, which are moved to the new vertex list.
facetT* qh_makenewfacet(setT* vertices, boolT toporient, facetT* horizon)
{
    for (vertexT **vertexp = qh_setelems<vertexT>(vertices), *vertex; (vertex = *vertexp++);)
    {
        if (!vertex->newlist)
        {
            qh_removevertex(vertex);
            qh_appendvertex(vertex);
        }
    }
    facetT* newfacet = qh_newfacet();
    newfacet->vertices = vertices;
    newfacet->toporient = toporient;
    qh_setappend(&newfacet->neighbors, horizon);
    qh_appendfacet(newfacet);
    return newfacet;
}

// 0x001ec840. the hyperplanes of the new facets that are not merging into the horizon.
void qh_makenewplanes()
{
    for (facetT* newfacet = qh_qh.newfacet_list; newfacet && newfacet->next; newfacet = newfacet->next)
    {
        if (!newfacet->mergehorizon)
            qh_setfacetplane(newfacet);
    }
    if (qh_qh.JOGGLEmax < REALmax / 2 && qh_qh.min_vertex > -wval_(Wnewvertexmax))
        qh_qh.min_vertex = -wval_(Wnewvertexmax);
}

// 0x001ed200. a new facet from the apex and each ridge of the visible facet with a horizon neighbor; coplanar horizon facets
// gather their new facets into a cycle.
facetT* qh_makenew_nonsimplicial(facetT* visible, vertexT* apex, int* numnew)
{
    facetT* newfacet = nullptr;
    for (ridgeT **ridgep = qh_setelems<ridgeT>(visible->ridges), *ridge; (ridge = *ridgep++);)
    {
        const unsigned ridgeid = ridge->id;
        facetT* neighbor = otherfacet_(ridge, visible);
        if (neighbor->visible)
        {
            // a ridge between two visible facets goes on the second visit
            if (!qh_qh.ONLYgood && neighbor->visitid == qh_qh.visit_id)
            {
                qh_setfree(&ridge->vertices);
                qh_memfree_(ridge, sizeof(ridgeT));
            }
        }
        else
        {
            const boolT toporient = ridge->top == visible;
            setT* vertices = qh_setnew(qh_qh.hull_dim);
            qh_setappend(&vertices, apex);
            qh_setappend_set(&vertices, ridge->vertices);
            newfacet = qh_makenewfacet(vertices, toporient, neighbor);
            (*numnew)++;
            if (neighbor->coplanar)
            {
                newfacet->mergehorizon = True;
                if (!neighbor->seen)
                {
                    newfacet->f.samecycle = newfacet;
                    neighbor->f.newcycle = newfacet;
                }
                else
                {
                    facetT* samecycle = neighbor->f.newcycle;
                    newfacet->f.samecycle = samecycle->f.samecycle;
                    samecycle->f.samecycle = newfacet;
                }
            }
            if (qh_qh.ONLYgood)
            {
                if (!neighbor->simplicial)
                    qh_setappend(&newfacet->ridges, ridge);
            }
            else
            {
                if (neighbor->seen)
                {
                    if (neighbor->simplicial)
                    {
                        fprintf(qh_qh.ferr, "qhull internal error (qh_makenew_nonsimplicial): simplicial f%d sharing two ridges with f%d\n",
                                neighbor->id, visible->id);
                        qh_errexit2(qh_ERRqhull, neighbor, visible);
                    }
                    qh_setappend(&neighbor->neighbors, newfacet);
                }
                else
                {
                    qh_setreplace(neighbor->neighbors, visible, newfacet);
                }
                if (neighbor->simplicial)
                {
                    qh_setdel(neighbor->ridges, ridge);
                    qh_setfree(&ridge->vertices);
                    qh_memfree(ridge, sizeof(ridgeT));
                }
                else
                {
                    qh_setappend(&newfacet->ridges, ridge);
                    if (toporient)
                        ridge->top = newfacet;
                    else
                        ridge->bottom = newfacet;
                }
                if (qh_qh.IStracing >= 4)
                    fprintf(qh_qh.ferr, "qh_makenew_nonsimplicial: created facet f%d from v%d and r%d of horizon f%d\n", newfacet->id, apex->id,
                            ridgeid, neighbor->id);
            }
        }
        neighbor->seen = True;
    }
    if (!qh_qh.ONLYgood)
        visible->ridges->e[0].p = nullptr;
    return newfacet;
}

// 0x001ed450. a new facet from the apex and each simplicial visible facet's ridge with a horizon neighbor.
facetT* qh_makenew_simplicial(facetT* visible, vertexT* apex, int* numnew)
{
    facetT* newfacet = nullptr;
    for (facetT **neighborp = qh_setelems<facetT>(visible->neighbors), *neighbor; (neighbor = *neighborp++);)
    {
        if (!neighbor->seen && !neighbor->visible)
        {
            int horizonskip;
            int visibleskip;
            setT* vertices = qh_facetintersect(neighbor, visible, &horizonskip, &visibleskip, 1);
            vertices->e[0].p = apex;
            const boolT flip = (horizonskip & 0x1) ^ (visibleskip & 0x1);
            boolT toporient;
            if (neighbor->toporient)
                toporient = horizonskip & 0x1;
            else
                toporient = (horizonskip & 0x1) ^ 0x1;
            newfacet = qh_makenewfacet(vertices, toporient, neighbor);
            (*numnew)++;
            if (neighbor->coplanar && (qh_qh.PREmerge || qh_qh.MERGEexact))
            {
                newfacet->f.samecycle = newfacet;
                newfacet->mergehorizon = True;
            }
            if (!qh_qh.ONLYgood)
                neighbor->neighbors->e[horizonskip].p = newfacet;
            if (qh_qh.IStracing >= 4)
                fprintf(qh_qh.ferr,
                        "qh_makenew_simplicial: create facet f%d top %d from v%d and horizon f%d skip %d top %d and visible f%d skip %d, flip? %d\n",
                        newfacet->id, toporient, apex->id, neighbor->id, horizonskip, neighbor->toporient, visible->id, visibleskip, flip);
        }
    }
    return newfacet;
}

// 0x001ed5a0. finds the neighbor across the new facet's newskip ridge in the hash table, or marks a duplicate ridge.
void qh_matchneighbor(facetT* newfacet, int newskip, int hashsize, int* hashcount)
{
    boolT newfound = False;
    const int hash = static_cast<int>(qh_gethash(hashsize, newfacet->vertices, qh_qh.hull_dim, 1, newfacet->vertices->e[newskip].p));
    if (qh_qh.IStracing >= 4)
        fprintf(qh_qh.ferr, "qh_matchneighbor: newfacet f%d skip %d hash %d hashcount %d\n", newfacet->id, newskip, hash, *hashcount);
    zinc_(Zhashlookup);
    int scan;
    facetT* facet;
    for (scan = hash; (facet = SETelem_<facetT>(qh_qh.hash_table, scan)); scan = (scan + 1 >= hashsize ? 0 : scan + 1))
    {
        if (facet == newfacet)
        {
            newfound = True;
            continue;
        }
        zinc_(Zhashtests);
        int skip;
        boolT same;
        if (qh_matchvertices(1, newfacet->vertices, newskip, facet->vertices, &skip, &same))
        {
            if (newfacet->vertices->e[newskip].p == facet->vertices->e[skip].p)
            {
                qh_precision("two facets with the same vertices");
                fprintf(qh_qh.ferr, "qhull precision error: Vertex sets are the same for f%d and f%d.  Can not force output.\n", facet->id,
                        newfacet->id);
                qh_errexit2(qh_ERRprec, facet, newfacet);
            }
            const boolT ismatch = same == (newfacet->toporient ^ facet->toporient);
            facetT* matchfacet = SETelem_<facetT>(facet->neighbors, skip);
            if (ismatch && !matchfacet)
            {
                facet->neighbors->e[skip].p = newfacet;
                newfacet->neighbors->e[newskip].p = facet;
                (*hashcount)--;
                if (qh_qh.IStracing >= 4)
                    fprintf(qh_qh.ferr, "qh_matchneighbor: f%d skip %d matched with new f%d skip %d\n", facet->id, skip, newfacet->id, newskip);
                return;
            }
            if (!qh_qh.PREmerge && !qh_qh.MERGEexact)
            {
                qh_precision("a ridge with more than two neighbors");
                fprintf(qh_qh.ferr, "qhull precision error: facets f%d, f%d and f%d meet at a ridge with more than 2 neighbors.  Can not continue.\n",
                        facet->id, newfacet->id, getid_(matchfacet));
                qh_errexit2(qh_ERRprec, facet, newfacet);
            }
            newfacet->neighbors->e[newskip].p = qh_DUPLICATEridge;
            newfacet->dupridge = True;
            if (!newfacet->normal)
                qh_setfacetplane(newfacet);
            qh_addhash(newfacet, qh_qh.hash_table, hashsize, hash);
            (*hashcount)++;
            if (!facet->normal)
                qh_setfacetplane(facet);
            if (matchfacet != qh_DUPLICATEridge)
            {
                facet->neighbors->e[skip].p = qh_DUPLICATEridge;
                facet->dupridge = True;
                if (!facet->normal)
                    qh_setfacetplane(facet);
                if (matchfacet)
                {
                    const int matchskip = qh_setindex(matchfacet->neighbors, facet);
                    matchfacet->neighbors->e[matchskip].p = qh_DUPLICATEridge;
                    matchfacet->dupridge = True;
                    if (!matchfacet->normal)
                        qh_setfacetplane(matchfacet);
                    qh_addhash(matchfacet, qh_qh.hash_table, hashsize, hash);
                    *hashcount += 2;
                }
            }
            if (qh_qh.IStracing >= 4)
                fprintf(qh_qh.ferr, "qh_matchneighbor: new f%d skip %d duplicates ridge for f%d skip %d matching f%d ismatch %d at hash %d\n",
                        newfacet->id, newskip, facet->id, skip, matchfacet == qh_DUPLICATEridge ? -2 : getid_(matchfacet), ismatch, hash);
            return;
        }
    }
    if (!newfound)
        qh_qh.hash_table->e[scan].p = newfacet;
    (*hashcount)++;
    if (qh_qh.IStracing >= 4)
        fprintf(qh_qh.ferr, "qh_matchneighbor: no match for f%d skip %d at hash %d\n", newfacet->id, newskip, hash);
}

// 0x001ed910. links the new facets to each other through a hash of their ridges.
void qh_matchnewfacets()
{
    int numnew = 0;
    int hashcount = 0;
    const int dim = qh_qh.hull_dim;
    if (qh_qh.IStracing >= 1)
        fprintf(qh_qh.ferr, "qh_matchnewfacets: match neighbors for new facets.\n");
    for (facetT* newfacet = qh_qh.newfacet_list; newfacet && newfacet->next; newfacet = newfacet->next)
    {
        numnew++;
        // only the horizon neighbor is known: clear the rest
        setT* neighbors = newfacet->neighbors;
        neighbors->e[neighbors->maxsize].i = dim + 1;
        memset(&neighbors->e[1].p, 0, dim * SETelemsize);
    }
    qh_newhashtable(numnew * (qh_qh.hull_dim - 1));
    const int hashsize = qh_setsize(qh_qh.hash_table);
    for (facetT* newfacet = qh_qh.newfacet_list; newfacet && newfacet->next; newfacet = newfacet->next)
    {
        for (int newskip = 1; newskip < qh_qh.hull_dim; newskip++)
            qh_matchneighbor(newfacet, newskip, hashsize, &hashcount);
    }
    if (hashcount)
    {
        for (facetT* newfacet = qh_qh.newfacet_list; newfacet && newfacet->next; newfacet = newfacet->next)
        {
            if (newfacet->dupridge)
            {
                const int neighbor_n = qh_setsize(newfacet->neighbors);
                for (int neighbor_i = 0; neighbor_i < neighbor_n; neighbor_i++)
                {
                    if (newfacet->neighbors->e[neighbor_i].p == qh_DUPLICATEridge)
                        qh_matchduplicates(newfacet, neighbor_i, hashsize, &hashcount);
                }
            }
        }
    }
    if (hashcount)
    {
        fprintf(qh_qh.ferr, "qhull internal error (qh_matchnewfacets): %d neighbors did not match up\n", hashcount);
        qh_printhashtable(qh_qh.ferr);
        qh_errexit(qh_ERRqhull, nullptr, nullptr);
    }
    if (qh_qh.IStracing >= 2)
    {
        int numfree = 0;
        const int facet_n = qh_setsize(qh_qh.hash_table);
        for (int facet_i = 0; facet_i < facet_n; facet_i++)
        {
            if (!qh_qh.hash_table->e[facet_i].p)
                numfree++;
        }
        fprintf(qh_qh.ferr, "qh_matchnewfacets: %d new facets, %d unused hash entries .  hashsize %d\n", numnew, numfree,
                qh_setsize(qh_qh.hash_table));
    }
    qh_setfree(&qh_qh.hash_table);
    if (qh_qh.PREmerge || qh_qh.MERGEexact)
    {
        if (qh_qh.IStracing >= 4)
            qh_printfacetlist(qh_qh.newfacet_list, nullptr, qh_ALL);
        for (facetT* newfacet = qh_qh.newfacet_list; newfacet && newfacet->next; newfacet = newfacet->next)
        {
            if (newfacet->normal)
                qh_checkflipped(newfacet, nullptr, qh_ALL);
        }
    }
    else if (qh_qh.FORCEoutput)
    {
        qh_checkflipped_all(qh_qh.newfacet_list);
    }
}

// 0x001ec8b0. whether the vertex sets match apart from skipA and one other in verticesB (skipB); same says whether the
// skips have the same parity.
boolT qh_matchvertices(int firstindex, setT* verticesA, int skipA, setT* verticesB, int* skipB, boolT* same)
{
    vertexT** elemAp = reinterpret_cast<vertexT**>(&verticesA->e[firstindex].p);
    vertexT** elemBp = reinterpret_cast<vertexT**>(&verticesB->e[firstindex].p);
    vertexT** skipAp = reinterpret_cast<vertexT**>(&verticesA->e[skipA].p);
    vertexT** skipBp = nullptr;
    do
    {
        if (elemAp != skipAp)
        {
            while (*elemAp != *elemBp++)
            {
                if (skipBp)
                    return False;
                skipBp = elemBp;
            }
        }
    } while (*(++elemAp));
    if (!skipBp)
        skipBp = ++elemBp;
    *skipB = static_cast<int>(skipBp - reinterpret_cast<vertexT**>(&verticesB->e[1].p));
    *same = !((skipA & 0x1) ^ (*skipB & 0x1));
    if (qh_qh.IStracing >= 4)
        fprintf(qh_qh.ferr, "qh_matchvertices: matched by skip %d (v%d) and skip %d (v%d) same? %d\n", skipA, (*skipAp)->id, *skipB,
                (*(skipBp - 1))->id, *same);
    return True;
}

// 0x001ec970
facetT* qh_newfacet()
{
    facetT* facet = static_cast<facetT*>(qh_memalloc_(sizeof(facetT)));
    memset(facet, 0, sizeof(facetT));
    if (qh_qh.facet_id == qh_qh.tracefacet_id)
        qh_qh.tracefacet = facet;
    facet->id = qh_qh.facet_id++;
    facet->neighbors = qh_setnew(qh_qh.hull_dim);
    facet->furthestdist = 0.f;
    if (qh_qh.FORCEoutput && qh_qh.APPROXhull)
        facet->maxoutside = qh_qh.MINoutside;
    else
        facet->maxoutside = qh_qh.DISTround;
    facet->simplicial = True;
    facet->good = True;
    facet->newfacet = True;
    if (qh_qh.IStracing >= 4)
        fprintf(qh_qh.ferr, "qh_newfacet: created facet f%d\n", facet->id);
    return facet;
}

// 0x001eca40
ridgeT* qh_newridge()
{
    ridgeT* ridge = static_cast<ridgeT*>(qh_memalloc_(sizeof(ridgeT)));
    memset(ridge, 0, sizeof(ridgeT));
    zinc_(Ztotridges);
    if (qh_qh.ridge_id == 0xFFFFFF)
        fprintf(qh_qh.ferr,
                "qhull warning: more than %d ridges.  Id field overflows and two ridges\nmay have the same identifier.  Otherwise output ok.\n",
                0xFFFFFF);
    ridge->id = qh_qh.ridge_id++;
    if (qh_qh.IStracing >= 4)
        fprintf(qh_qh.ferr, "qh_newridge: created ridge r%d\n", ridge->id);
    return ridge;
}

// 0x001ecb10. the point's index in the input, -1 unknown, -2 the interior point, -3 none.
int qh_pointid(pointT* point)
{
    if (!point)
        return -3;
    if (point == qh_qh.interior_point)
        return -2;
    if (point >= qh_qh.first_point && point < qh_qh.first_point + qh_qh.num_points * qh_qh.hull_dim)
        return static_cast<int>((point - qh_qh.first_point) / qh_qh.hull_dim);
    const int id = qh_setindex(qh_qh.other_points, point);
    if (id != -1)
        return id + qh_qh.num_points;
    return -1;
}

// 0x001ecb80
void qh_removefacet(facetT* facet)
{
    facetT* next = facet->next;
    facetT* previous = facet->previous;
    if (facet == qh_qh.newfacet_list)
        qh_qh.newfacet_list = next;
    if (facet == qh_qh.facet_next)
        qh_qh.facet_next = next;
    if (facet == qh_qh.visible_list)
        qh_qh.visible_list = next;
    if (previous)
    {
        previous->next = next;
        next->previous = previous;
    }
    else
    {
        qh_qh.facet_list = next;
        qh_qh.facet_list->previous = nullptr;
    }
    qh_qh.num_facets--;
    if (qh_qh.IStracing >= 4)
        fprintf(qh_qh.ferr, "qh_removefacet: remove f%d from facet_list\n", facet->id);
}

// 0x001ecc00
void qh_removevertex(vertexT* vertex)
{
    vertexT* next = vertex->next;
    vertexT* previous = vertex->previous;
    if (vertex == qh_qh.newvertex_list)
        qh_qh.newvertex_list = next;
    if (previous)
    {
        previous->next = next;
        next->previous = previous;
    }
    else
    {
        qh_qh.vertex_list = vertex->next;
        qh_qh.vertex_list->previous = nullptr;
    }
    qh_qh.num_vertices--;
    if (qh_qh.IStracing >= 4)
        fprintf(qh_qh.ferr, "qh_removevertex: remove v%d from vertex_list\n", vertex->id);
}

// 0x001ecc70. moves the vertex neighbors from the visible facets to the new facets and deletes the vertices left inside.
void qh_updatevertices()
{
    if (qh_qh.IStracing >= 3)
        fprintf(qh_qh.ferr, "qh_updatevertices: delete interior vertices and update vertex->neighbors\n");
    if (qh_qh.VERTEXneighbors)
    {
        for (vertexT* vertex = qh_qh.newvertex_list; vertex && vertex->next; vertex = vertex->next)
        {
            for (facetT **neighborp = qh_setelems<facetT>(vertex->neighbors), *neighbor; (neighbor = *neighborp++);)
            {
                if (neighbor->visible)
                    neighborp[-1] = nullptr;
            }
            qh_setcompact(vertex->neighbors);
        }
        for (facetT* newfacet = qh_qh.newfacet_list; newfacet && newfacet->next; newfacet = newfacet->next)
        {
            for (vertexT **vertexp = qh_setelems<vertexT>(newfacet->vertices), *vertex; (vertex = *vertexp++);)
                qh_setappend(&vertex->neighbors, newfacet);
        }
        for (facetT* visible = qh_qh.visible_list; visible && visible->visible; visible = visible->next)
        {
            for (vertexT **vertexp = qh_setelems<vertexT>(visible->vertices), *vertex; (vertex = *vertexp++);)
            {
                if (vertex->newlist || vertex->deleted)
                    continue;
                facetT* neighbor = nullptr;
                for (facetT** neighborp = qh_setelems<facetT>(vertex->neighbors); (neighbor = *neighborp++);)
                {
                    if (!neighbor->visible)
                        break;
                }
                if (neighbor)
                {
                    qh_setdel(vertex->neighbors, visible);
                }
                else
                {
                    vertex->deleted = True;
                    qh_setappend(&qh_qh.del_vertices, vertex);
                    if (qh_qh.IStracing >= 2)
                        fprintf(qh_qh.ferr, "qh_updatevertices: delete vertex p%d (v%d) in f%d\n", qh_pointid(vertex->point), vertex->id, visible->id);
                }
            }
        }
    }
    else
    {
        for (facetT* visible = qh_qh.visible_list; visible && visible->visible; visible = visible->next)
        {
            for (vertexT **vertexp = qh_setelems<vertexT>(visible->vertices), *vertex; (vertex = *vertexp++);)
            {
                if (!vertex->newlist && !vertex->deleted)
                {
                    vertex->deleted = True;
                    qh_setappend(&qh_qh.del_vertices, vertex);
                    if (qh_qh.IStracing >= 2)
                        fprintf(qh_qh.ferr, "qh_updatevertices: delete vertex p%d (v%d) in f%d\n", qh_pointid(vertex->point), vertex->id, visible->id);
                }
            }
        }
    }
}
