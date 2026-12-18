#include "lens.h"
typedef struct {
    int tab, sort;
    Node *dir;
    Node **list;
    Node **pending;
    size_t count, index, first;
    char query[128];
    bool editing, help, dirty;
} View;
static const char *const tabs[] = {"Browse", "Directories", "Files", "Types", "Duplicates"};
static const char *const sorts[] = {"Size", "Name", "Modified"};
static void clip(const char *raw, int width) {
    if (width < 1)
        return;
    char *safe = clean(raw);
    size_t n = strlen(safe);
    if (n > (size_t)width) {
        size_t k = (size_t)width - 1;
        while (k && ((unsigned char)safe[k] & 192) == 128)
            k--;
        safe[k] = '\0';
        printf("%s~", safe);
    } else
        fputs(safe, stdout);
    free(safe);
}
static int group_order(const void *a, const void *b) {
    const Node *x = *(Node *const *)a, *y = *(Node *const *)b;
    return x->group == y->group ? by_name(a, b) : x->group < y->group ? -1 : 1;
}
static void refresh(const Scan *s, View *v) {
    v->count = v->index = v->first = 0;
    v->dirty = false;
    if (v->tab == 3) {
        v->count = s->ne;
        return;
    }
    if (!v->tab) {
        size_t pending = 0;
        Node *dir = v->dir;
        for (;;) {
            if (dir) {
                size_t begin = pending;
                for (Node *child = dir->child; child; child = child->next)
                    v->pending[pending++] = child;
                qsort(v->pending + begin, pending - begin, sizeof(Node *),
                      v->sort == 1   ? by_name
                      : v->sort == 2 ? by_date
                                     : by_size);
                for (size_t j = 0; j < (pending - begin) / 2; j++) {
                    Node *tmp = v->pending[begin + j];
                    v->pending[begin + j] = v->pending[pending - 1 - j];
                    v->pending[pending - 1 - j] = tmp;
                }
            }
            if (!pending)
                break;
            Node *n = v->pending[--pending];
            if (contains(n->name, v->query))
                v->list[v->count++] = n;
            dir = n->expanded ? n : NULL;
        }
        return;
    } else {
        for (size_t i = 1; i < s->count; i++) {
            Node *n = s->nodes[i];
            if (n->alias || (v->tab == 1 && !n->m.dir) || (v->tab == 2 && n->m.dir) ||
                (v->tab == 4 && !n->group))
                continue;
            if (contains(n->name, v->query))
                v->list[v->count++] = n;
        }
    }
    qsort(v->list, v->count, sizeof(Node *),
          v->tab == 4    ? group_order
          : v->sort == 1 ? by_name
          : v->sort == 2 ? by_date
                         : by_size);
}
static void line(int row) {
    printf("\033[%d;1H\033[2K", row);
}
static void render(const Scan *s, View *v) {
    int w, h;
    dimensions(&w, &h);
    if (w > 240)
        w = 240;
    const char *accent = s->opt.color ? "\033[1;36m" : "", *mute = s->opt.color ? "\033[2m" : "",
               *off = s->opt.color ? "\033[0m" : "";
    char a[32], b[32], text[512];
    Node *root = s->nodes[0];
    if (w < 38 || h < 11) {
        printf("\033[2J\033[H");
        clip("Resize to 38 x 11 or press q", w - 1);
        fflush(stdout);
        return;
    }
    int rows = h - 8;
    if (v->index < v->first)
        v->first = v->index;
    if (v->index >= v->first + (size_t)rows)
        v->first = v->index - (size_t)rows + 1;
    line(1);
    printf("%s DISKLENS %s", accent, off);
    snprintf(text, sizeof text,
             " %s   %zu files   %zu dirs   %.2fs scan + %.2fs verify   %zu errors",
             units(root->total, s->opt.bytes, a), s->files, s->dirs, s->seconds, s->dup_seconds,
             s->errors);
    clip(text, w - 11);
    line(2);
    if (s->disk) {
        double f = (double)s->used / (double)s->disk;
        int width = w > 80 ? 26 : 10;
        printf(" %s", accent);
        bar(f, width, s->opt.ascii);
        printf("%s", off);
        snprintf(text, sizeof text, " %.1f%% disk   %s available   %s duplicate estimate", 100 * f,
                 units(s->available, s->opt.bytes, a), units(s->reclaim, s->opt.bytes, b));
        clip(text, w - width - 2);
    } else
        printf(" Disk capacity unavailable");
    line(3);
    for (int i = 0; i < 5; i++)
        printf("%s%s%d%s%s%s", i == v->tab ? accent : mute, i == v->tab ? " [" : "  ", i + 1,
               w > 68 ? " " : ":",
               w > 68 ? tabs[i] : (const char *[]){"Dir", "Top", "Fil", "Ext", "Dup"}[i],
               i == v->tab ? "]" : "");
    printf("%s", off);
    line(4);
    printf(" %s  ", tabs[v->tab]);
    if (!v->tab) {
        char *p = path_of(v->dir);
        clip(p, w - 12);
        free(p);
    } else if (v->tab == 4)
        printf("%zu groups", s->ng);
    else if (v->tab == 3)
        printf("by logical size");
    line(5);
    printf("%s", mute);
    snprintf(text, sizeof text, " %zu / %zu   %s    %s", v->count ? v->index + 1 : 0, v->count,
             v->tab == 4   ? "Group"
             : v->tab == 3 ? "Size"
                           : sorts[v->sort],
             v->query);
    clip(text, w - 1);
    printf("%s", off);
    static const char *const help[] = {"Keyboard shortcuts",
                                       "Up / Down     Select an item",
                                       "Enter / Right Open directory",
                                       "Back / Left   Parent directory",
                                       "Space         Expand or collapse",
                                       "1-5 or Tab    Switch views",
                                       "/             Filter names",
                                       "Esc           Clear search",
                                       "s             Size, name, date",
                                       "r             Rescan from root",
                                       "?             Close this help",
                                       "q             Quit"};
    for (int i = 0; i < rows; i++) {
        line(i + 6);
        size_t j = v->first + (size_t)i;
        if (v->help) {
            if ((size_t)i < sizeof help / sizeof *help)
                clip(help[i], w - 1);
            continue;
        }
        if (j >= v->count) {
            if (!i)
                printf(" No matching entries");
            continue;
        }
        bool selected = j == v->index;
        if (selected)
            printf("%s", accent);
        printf("%s", selected ? "> " : "  ");
        Bucket *type = v->tab == 3 ? s->extensions + j : NULL;
        Node *n = type ? NULL : v->list[j];
        U64 bytes = type ? type->bytes : n->total;
        const char *str = units(bytes, s->opt.bytes, a);
        int used = 2 + printf("%12s  ", str);
        if (w >= 66) {
            U64 total = v->tab ? root->total : v->dir->total;
            double f = total ? (double)bytes / (double)total : 0;
            bar(f, 10, s->opt.ascii);
            used += 10 + printf(" %5.1f%%  ", f * 100);
        }
        if (type) {
            used += printf("%zu  ", type->count);
            clip(type->label, w - used - 1);
        } else {
            if (v->tab == 4)
                used += printf("#%u ", n->group);
            if (!v->tab) {
                unsigned depth = n->depth - v->dir->depth - 1;
                for (unsigned k = 0; k < depth && used + 10 < w; k++) {
                    printf("  ");
                    used += 2;
                }
                printf("%s", n->m.dir   ? (n->expanded ? (s->opt.ascii ? "- " : "▾ ")
                                                       : (s->opt.ascii ? "+ " : "▸ "))
                             : n->alias ? "= "
                                        : "  ");
                used += 2;
            }
            if (w >= 96 && v->sort == 2) {
                time_t date = (time_t)n->m.modified;
                struct tm *tm = localtime(&date);
                if (tm && strftime(b, sizeof b, "%Y-%m-%d", tm))
                    used += printf("%s  ", b);
            }
            clip(n->name, w - used - 1);
        }
        printf("%s", off);
    }
    line(h - 2);
    if (v->editing) {
        printf(" / ");
        clip(v->query, w - 5);
        printf("_");
    } else if (v->count && v->tab != 3 && !v->help) {
        Node *n = v->list[v->index];
        char *p = path_of(n);
        printf(" ");
        clip(p, w - 2);
        free(p);
    }
    line(h - 1);
    if (s->errors)
        printf(" Incomplete scan (%zu errors)", s->errors);
    else
        clip(v->editing ? " Enter apply   Esc clear"
             : w < 62   ? " Enter open   / find   s sort"
                        : " Enter open   Back parent   / search   s sort   r rescan",
             w - 1);
    line(h);
    printf("%s", accent);
    clip(" Tab views   ? help   q quit", w - 1);
    printf("%s", off);
    fflush(stdout);
}
bool dashboard(const Scan *s) {
    View v = {.dir = s->nodes[0], .dirty = true, .list = alloc(s->count, sizeof(Node *))};
    v.pending = alloc(s->count, sizeof(Node *));
    bool again = false;
    while (!cancelled() && !ferror(stdout)) {
        if (v.dirty)
            refresh(s, &v);
        render(s, &v);
        int c = key();
        if (c == RESIZED)
            continue;
        if (v.editing) {
            size_t n = strlen(v.query);
            if (c == 27) {
                v.query[0] = 0;
                v.editing = false;
            } else if (c == 10 || c == 13)
                v.editing = false;
            else if ((c == 127 || c == 8) && n) {
                do {
                    n--;
                } while (n && ((unsigned char)v.query[n] & 192) == 128);
                v.query[n] = 0;
            } else if (c >= 32 && c < 256 && c != 127 && n < sizeof v.query - 1) {
                v.query[n] = (char)c;
                v.query[n + 1] = 0;
            }
            v.dirty = true;
            continue;
        }
        if (c == 'q')
            break;
        if (c == '?' || v.help) {
            v.help = !v.help;
            continue;
        }
        if (c == 'r') {
            again = true;
            break;
        }
        if (c == 32 && !v.tab && v.count && v.list[v.index]->m.dir) {
            Node *selected = v.list[v.index];
            selected->expanded = !selected->expanded;
            size_t pos = v.index, first = v.first;
            refresh(s, &v);
            v.index = pos;
            v.first = first;
            continue;
        }
        if (c == UP && v.index)
            v.index--;
        else if (c == DOWN && v.index + 1 < v.count)
            v.index++;
        else if (c == 's' && v.tab < 3) {
            v.sort = (v.sort + 1) % 3;
            v.dirty = true;
        } else if (c == '/' && v.tab != 3) {
            v.editing = true;
        } else if (c == 27) {
            v.query[0] = 0;
            v.dirty = true;
        } else if ((c >= '1' && c <= '5') || c == '\t') {
            v.tab = c == '\t' ? (v.tab + 1) % 5 : c - '1';
            v.query[0] = 0;
            v.dirty = true;
        } else if ((c == LEFT || c == 8 || c == 127) && v.dir->parent) {
            v.dir = v.dir->parent;
            v.tab = 0;
            v.dirty = true;
            v.query[0] = 0;
        } else if ((c == RIGHT || c == 10 || c == 13) && v.tab != 3 && v.count &&
                   v.list[v.index]->m.dir) {
            v.dir = v.list[v.index];
            v.tab = 0;
            v.dirty = true;
            v.query[0] = 0;
        }
    }
    free(v.list);
    free(v.pending);
    return again;
}
