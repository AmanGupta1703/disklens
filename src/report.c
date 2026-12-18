#include "lens.h"
static void string(const char *raw, Format f) {
    char *s = validated(raw, f != JSON);
    if (f != HTML)
        putchar('"');
    if (f == CSV) {
        const char *p = s;
        while (*p == ' ')
            p++;
        if (*p && strchr("=+-@", *p))
            putchar('\'');
    }
    for (const char *p = s; *p; p++) {
        if (f == JSON && ((unsigned char)*p < 32 || (unsigned char)*p == 127)) {
            printf("\\u%04x", (unsigned)(unsigned char)*p);
        } else if (f == JSON && (unsigned char)*p == 194 && (unsigned char)p[1] <= 159) {
            printf("\\u%04x", (unsigned)(unsigned char)*++p);
        } else if (f == HTML) {
            if (*p == '<')
                fputs("&lt;", stdout);
            else if (*p == '>')
                fputs("&gt;", stdout);
            else if (*p == '&')
                fputs("&amp;", stdout);
            else if (*p == '"')
                fputs("&quot;", stdout);
            else if (*p == '\'')
                fputs("&#39;", stdout);
            else
                putchar(*p);
        } else {
            if (*p == '"')
                putchar(f == JSON ? '\\' : '"');
            if (f == JSON && *p == '\\')
                putchar('\\');
            putchar(*p);
        }
    }
    if (f != HTML)
        putchar('"');
    free(s);
}
static void path(Node *n, Format f) {
    char *p = path_of(n);
    string(p, f);
    free(p);
}
static void buckets(const char *name, const Bucket *v, size_t len) {
    printf(",\"%s\":[", name);
    for (size_t i = 0; i < len && !cancelled(); i++) {
        if (i)
            putchar(',');
        printf("{\"label\":");
        string(v[i].label, JSON);
        if (v[i].project) {
            printf(",\"project\":");
            path(v[i].project, JSON);
        }
        printf(",\"bytes\":%" PRIu64 ",\"files\":%zu}", v[i].bytes, v[i].count);
    }
    putchar(']');
}
static const char *boolean(bool b) {
    return b ? "true" : "false";
}
static void json(const Scan *s) {
    Node *root = s->nodes[0];
    printf("{\"root\":");
    path(root, JSON);
    printf(
        ",\"bytes\":%" PRIu64 ",\"allocated\":%" PRIu64 ",\"files\":%zu,\"directories\":%zu,"
        "\"hidden\":%zu,\"hard_link_aliases\":%zu,\"skipped_links_special\":%zu,\"excluded\":%zu,"
        "\"empty_files\":%zu,\"empty_directories\":%zu,\"disk_bytes\":%" PRIu64 ",\"used\":%" PRIu64
        ",\"available\":%" PRIu64
        ",\"errors\":%zu,\"scan_seconds\":%.6f,\"duplicate_seconds\":%.6f,"
        "\"reclaimable_estimate\":%" PRIu64,
        root->total, root->allocated, s->files, s->dirs, s->hidden, s->aliases, s->links,
        s->excluded, s->empty_files, s->empty_dirs, s->disk, s->used, s->available, s->errors,
        s->seconds, s->dup_seconds, s->reclaim);
    buckets("extensions", s->extensions, s->ne);
    buckets("age", s->ages, 5);
    buckets("developer", s->dev, s->nd);
    printf(",\"duplicates\":[");
    for (size_t i = 0; i < s->ng && !cancelled(); i++) {
        Group g = s->groups[i];
        if (i)
            putchar(',');
        printf("{\"id\":%zu,\"estimate\":%" PRIu64 ",\"paths\":[", i + 1, g.reclaim);
        for (size_t j = 0; j < g.n; j++) {
            if (j)
                putchar(',');
            path(g.members[j], JSON);
        }
        printf("]}");
    }
    printf("],\"entries\":[");
    for (size_t i = 0; i < s->count && !cancelled(); i++) {
        Node *n = s->nodes[i];
        if (i)
            putchar(',');
        printf("{\"path\":");
        path(n, JSON);
        printf(",\"directory\":%s,\"bytes\":%" PRIu64 ",\"allocated\":%" PRIu64
               ",\"mtime\":%" PRId64
               ",\"alias\":%s,\"hidden\":%s,\"empty\":%s,\"listed\":%s,\"duplicate_group\":%u}",
               boolean(n->m.dir), n->total, n->allocated, n->m.modified, boolean(n->alias),
               boolean(n->m.hidden), boolean(is_empty(n)), boolean(n->listed), n->group);
    }
    puts("]}");
}
static void csv(const Scan *s) {
    printf("path,type,bytes,allocated,mtime,alias,hidden,empty,listed,duplicate_group,category,"
           "project,scan_errors\r\n");
    for (size_t i = 0; i < s->count && !cancelled(); i++) {
        Node *n = s->nodes[i];
        path(n, CSV);
        printf(",%s,%" PRIu64 ",%" PRIu64 ",%" PRId64 ",%d,%d,%d,%d,%u,",
               n->m.dir ? "directory" : "file", n->total, n->allocated, n->m.modified, n->alias,
               n->m.hidden, is_empty(n), n->listed, n->group);
        if (n->category)
            string(n->category, CSV);
        putchar(',');
        if (n->project)
            path(n->project, CSV);
        printf(",%zu\r\n", s->errors);
    }
}
static void header(void) {
    puts(
        "<!doctype html><html lang=en><meta charset=utf-8>"
        "<meta name=viewport content='width=device-width,initial-scale=1'>"
        "<meta http-equiv=Content-Security-Policy content=\"default-src 'none'; style-src "
        "'unsafe-inline'\">"
        "<title>DiskLens | Storage report</title><style>"
        ":root{color-scheme:light "
        "dark;--bg:#f3f6fa;--fg:#162539;--sub:#49637a;--card:white;--line:#dce5eb;--accent:#006964}"
        "@media(prefers-color-scheme:dark){:root{--bg:#0c1420;--fg:#e2eaf6;--sub:#aec1d6;--card:#"
        "142235;--line:#2b3b50;--accent:#62decc}}"
        "*{box-sizing:border-box}body{font:16px/1.5 "
        "system-ui,sans-serif;color:var(--fg);background:var(--bg);margin:0 "
        "auto;max-width:1040px;padding:4vw;overflow-wrap:anywhere}"
        "header,section,article{background:var(--card);border:1px solid "
        "var(--line);border-radius:16px;padding:clamp(14px,3vw,30px);margin-bottom:18px}"
        "b,summary{color:var(--accent)}h1{font-size:clamp(26px,5vw,52px);letter-spacing:-.04em;"
        "margin:8px 0}h2{margin:0 0 12px;font-size:21px}"
        "p,small{color:var(--sub)}.grid{display:grid;grid-template-columns:repeat(auto-fit,minmax("
        "min(100%,310px),1fr));gap:16px}"
        ".row{display:grid;grid-template-columns:minmax(0,1fr) 7em 6em;gap:10px;padding:10px "
        "0;border-bottom:1px solid var(--line);font-variant-numeric:tabular-nums}"
        ".row>*+*{text-align:right}.chart{display:flex;justify-content:space-between;gap:8px}"
        "progress{width:100%;height:12px;accent-color:var(--accent);margin-bottom:12px}"
        ".items{display:flex;flex-direction:column}input,label,summary{cursor:pointer}label{margin-"
        "right:10px}"
        "input:checked+label{color:var(--accent);font-weight:700}.name:checked~.items "
        ".row{order:var(--rank)}"
        ".small:checked~.items{flex-direction:column-reverse}details{padding:12px 0;border-top:1px "
        "solid var(--line)}"
        "@media(max-width:520px){.row{font-size:13px;grid-template-columns:1fr 6em 4em;gap:4px}}"
        "</style><header><b>DISKLENS &nbsp; / &nbsp; STORAGE REPORT</b>");
}
static void chart(const char *label, const Bucket *v, size_t n, U64 total) {
    printf("<article><h2>%s</h2>", label);
    for (size_t i = 0; i < n && !cancelled(); i++) {
        char b[32];
        printf("<div class=chart><span>");
        string(v[i].label, HTML);
        printf("</span><span>%s</span></div><progress aria-label='Share of scan' max=100 "
               "value=%.5f></progress>",
               units(v[i].bytes, false, b), total ? 100.0 * (double)v[i].bytes / (double)total : 0);
    }
    puts("</article>");
}
static void table(const Scan *s, bool dirs) {
    const char *id = dirs ? "d" : "f";
    Node **v = alloc(s->count, sizeof(Node *));
    size_t n = 0;
    for (size_t i = 1; i < s->count; i++) {
        Node *a = s->nodes[i];
        if (a->m.dir == dirs && !a->alias)
            v[n++] = a;
    }
    qsort(v, n, sizeof *v, by_size);
    if (n > s->opt.top)
        n = s->opt.top;
    Node **alpha = alloc(n, sizeof(Node *));
    memcpy(alpha, v, n * sizeof *v);
    qsort(alpha, n, sizeof *v, by_name);
    for (size_t i = 0; i < n; i++)
        alpha[i]->rank = i;
    free(alpha);
    printf("<section><h2>Largest %s</h2>Sort by "
           "<input type=radio id=%s1 name=%s checked><label for=%s1>Largest</label>"
           "<input type=radio class=small id=%s2 name=%s><label for=%s2>Smallest</label>"
           "<input type=radio class=name id=%s3 name=%s><label for=%s3>Name</label>"
           "<div class=row><b>Path</b><b>Size</b><b>Share</b></div><div class=items>",
           dirs ? "directories" : "files", id, id, id, id, id, id, id, id, id);
    for (size_t i = 0; i < n && !cancelled(); i++) {
        char b[32];
        Node *a = v[i];
        printf("<div class=row style='--rank:%zu'><span>", a->rank);
        path(a, HTML);
        printf("</span><span title='%" PRIu64 " bytes'>%s</span><span>%.2f%%</span></div>",
               a->total, units(a->total, s->opt.bytes, b),
               s->nodes[0]->total ? 100.0 * (double)a->total / (double)s->nodes[0]->total : 0);
    }
    free(v);
    puts("</div></section>");
}
static void html(const Scan *s) {
    Node *root = s->nodes[0];
    char b[32];
    header();
    printf("<h1>%s in %zu files</h1><div>", units(root->total, s->opt.bytes, b), s->files);
    path(root, HTML);
    printf("</div><p>%zu directories &middot; %s allocated &middot; %.3f s scan &middot; %zu "
           "excluded &middot; %zu links/special skipped</p>",
           s->dirs, units(root->allocated, s->opt.bytes, b), s->seconds, s->excluded, s->links);
    if (s->errors)
        printf("<strong>Incomplete scan &middot; %zu errors</strong>", s->errors);
    if (s->disk)
        printf("<div>Volume &middot; %s available</div><progress aria-label='Volume usage' max=100 "
               "value=%.4f></progress>",
               units(s->available, s->opt.bytes, b), 100.0 * (double)s->used / (double)s->disk);
    puts("</header><div class=grid>");
    chart("File types", s->extensions, s->ne > 8 ? 8 : s->ne, root->total);
    chart("Last modified", s->ages, 5, root->total);
    puts("</div>");
    table(s, true);
    table(s, false);
    printf("<section><h2>Verified copies</h2><p>%zu groups &middot; %s potentially reclaimable. "
           "Shared blocks can reduce actual savings.</p>",
           s->ng, units(s->reclaim, s->opt.bytes, b));
    for (size_t i = 0; i < s->ng && !cancelled(); i++) {
        Group g = s->groups[i];
        printf("<details><summary>%zu copies of %s</summary><ul>", g.n,
               units(g.members[0]->total, s->opt.bytes, b));
        for (size_t j = 0; j < g.n; j++) {
            printf("<li>");
            path(g.members[j], HTML);
            puts("</li>");
        }
        puts("</ul></details>");
    }
    puts("</section><section><h2>Development storage</h2><p>Review build reproducibility and "
         "backups with each owner. These categories can contain unique data.</p>");
    for (size_t i = 0; i < s->nd && !cancelled(); i++) {
        Bucket d = s->dev[i];
        printf("<div class=row><span>");
        path(d.project, HTML);
        printf("<br><small>");
        string(d.label, HTML);
        printf("</small></span><span>%s</span><span>%zu files</span></div>",
               units(d.bytes, s->opt.bytes, b), d.count);
    }
    puts("</section><small>DiskLens " DL_VERSION
         " &middot; Read-only snapshot &middot; Directory totals overlap</small></html>");
}
void report(const Scan *s) {
    switch (s->opt.format) {
    case JSON:
        json(s);
        break;
    case CSV:
        csv(s);
        break;
    case HTML:
        html(s);
        break;
    }
}
