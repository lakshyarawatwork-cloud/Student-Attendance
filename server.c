#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <ctype.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>

#define PORT 8080
#define DB_STUDENTS "erp_students.dat"
#define DB_SCHEDULE "erp_schedule.dat"
#define ADMIN_PASS "admin123"

typedef struct {
    int present;
    int total;
} SubjectStat;

typedef struct {
    int id;
    char name[64];
    char roll[32];
    SubjectStat subjects[4]; 
} Student;

typedef struct {
    char day[10];
    char time[10];
    char title[64];
    char room[16];
} ClassSlot;

const char *SUB_NAMES[] = {"Architecture", "Algorithms", "Mathematics", "Laboratories"};

typedef struct {
    char *data;
    size_t length;
    size_t capacity;
} StringBuilder;

StringBuilder* sb_create() {
    StringBuilder *sb = malloc(sizeof(StringBuilder));
    sb->capacity = 8192; 
    sb->data = malloc(sb->capacity);
    sb->data[0] = '\0';
    sb->length = 0;
    return sb;
}

void sb_append(StringBuilder *sb, const char *str) {
    size_t len = strlen(str);
    if (sb->length + len + 1 >= sb->capacity) {
        sb->capacity = (sb->capacity + len) * 2;
        sb->data = realloc(sb->data, sb->capacity);
    }
    memcpy(sb->data + sb->length, str, len);
    sb->length += len;
    sb->data[sb->length] = '\0';
}

void sb_free(StringBuilder *sb) {
    free(sb->data);
    free(sb);
}

int db_load_students(Student *arr) {
    FILE *fp = fopen(DB_STUDENTS, "rb");
    if (!fp) return 0;
    int count;
    if (fread(&count, sizeof(int), 1, fp) != 1) { fclose(fp); return 0; }
    fread(arr, sizeof(Student), count, fp);
    fclose(fp);
    return count;
}

void db_save_students(Student *arr, int count) {
    FILE *fp = fopen(DB_STUDENTS, "wb");
    if (!fp) return;
    fwrite(&count, sizeof(int), 1, fp);
    fwrite(arr, sizeof(Student), count, fp);
    fclose(fp);
}

int db_load_schedule(ClassSlot *arr) {
    FILE *fp = fopen(DB_SCHEDULE, "rb");
    if (!fp) return 0;
    int count;
    if (fread(&count, sizeof(int), 1, fp) != 1) { fclose(fp); return 0; }
    fread(arr, sizeof(ClassSlot), count, fp);
    fclose(fp);
    return count;
}

void db_save_schedule(ClassSlot *arr, int count) {
    FILE *fp = fopen(DB_SCHEDULE, "wb");
    if (!fp) return;
    fwrite(&count, sizeof(int), 1, fp);
    fwrite(arr, sizeof(ClassSlot), count, fp);
    fclose(fp);
}

void url_decode(char *dst, const char *src) {
    char a, b;
    while (*src) {
        if ((*src == '%') && ((a = src[1]) && (b = src[2])) && (isxdigit(a) && isxdigit(b))) {
            if (a >= 'a') a -= 'a'-'A'; if (a >= 'A') a -= ('A' - 10); else a -= '0';
            if (b >= 'a') b -= 'a'-'A'; if (b >= 'A') b -= ('A' - 10); else b -= '0';
            *dst++ = 16*a+b; src+=3;
        } else if (*src == '+') { *dst++ = ' '; src++; } 
        else { *dst++ = *src++; }
    }
    *dst = '\0';
}

void http_send_response(int sock, int status, char *content_type, char *body, char *extra_headers) {
    char header_buf[4096];
    sprintf(header_buf, 
        "HTTP/1.1 %d OK\r\n"
        "Content-Type: %s\r\n"
        "Content-Length: %ld\r\n"
        "Connection: close\r\n"
        "%s\r\n", 
        status, content_type, strlen(body), extra_headers ? extra_headers : "");
    
    send(sock, header_buf, strlen(header_buf), 0);
    send(sock, body, strlen(body), 0);
}

void http_redirect(int sock, char *location, char *set_cookie) {
    char extra[1024];
    sprintf(extra, "Location: %s\r\n%s", location, set_cookie ? set_cookie : "");
    http_send_response(sock, 303, "text/html", "", extra);
}

void view_head(StringBuilder *sb, int is_login) {
    sb_append(sb, "<!DOCTYPE html><html lang='en'><head><meta charset='UTF-8'><title>Platinum ERP</title>");
    sb_append(sb, "<script src='https://cdn.tailwindcss.com'></script><script src='https://cdn.jsdelivr.net/npm/chart.js'></script>");
    sb_append(sb, "<link rel='stylesheet' href='https://cdnjs.cloudflare.com/ajax/libs/font-awesome/6.4.0/css/all.min.css'>");
    sb_append(sb, "<style>@import url('https://fonts.googleapis.com/css2?family=Outfit:wght@300;500;700&display=swap'); body { font-family: 'Outfit', sans-serif; background: #0f172a; color: white; }");
    sb_append(sb, ".glass { background: rgba(30, 41, 59, 0.7); backdrop-filter: blur(12px); border: 1px solid rgba(255,255,255,0.08); }");
    sb_append(sb, ".card-hover { transition: all 0.3s; } .card-hover:hover { transform: translateY(-4px); border-color: #6366f1; box-shadow: 0 10px 20px -5px rgba(99,102,241,0.3); }</style></head>");
    
    if (is_login) sb_append(sb, "<body class='flex items-center justify-center h-screen overflow-hidden bg-slate-950'>");
    else sb_append(sb, "<body class='flex h-screen overflow-hidden bg-slate-950'>");
}

void view_sidebar(StringBuilder *sb) {
    sb_append(sb, "<aside class='w-64 bg-slate-900 border-r border-slate-800 flex flex-col z-20'>");
    sb_append(sb, "<div class='h-20 flex items-center px-8 border-b border-slate-800'><i class='fas fa-layer-group text-indigo-500 text-2xl mr-3'></i><span class='font-bold text-xl'>Platinum</span></div>");
    sb_append(sb, "<nav class='flex-1 p-4 space-y-2'>");
    sb_append(sb, "<a href='/' class='flex items-center gap-4 px-4 py-3 text-slate-400 hover:bg-slate-800 hover:text-white rounded-xl transition'><i class='fas fa-chart-pie w-5'></i> Dashboard</a>");
    sb_append(sb, "<a href='/schedule' class='flex items-center gap-4 px-4 py-3 text-slate-400 hover:bg-slate-800 hover:text-white rounded-xl transition'><i class='fas fa-calendar-alt w-5'></i> Schedule</a>");
    sb_append(sb, "</nav><div class='p-4 border-t border-slate-800'><a href='/logout' class='block w-full text-center py-2 text-red-400 hover:bg-red-500/10 rounded-lg transition'>Sign Out</a></div></aside>");
    sb_append(sb, "<div class='flex-1 flex flex-col relative overflow-hidden'><header class='h-20 border-b border-slate-800 flex items-center justify-between px-8 bg-slate-900/80 backdrop-blur'><h2 class='text-xl font-bold'>Overview</h2><div class='w-10 h-10 rounded-full bg-indigo-600 flex items-center justify-center font-bold'>A</div></header><main class='flex-1 overflow-y-auto p-8'>");
}

void render_login(int sock, char *err_msg) {
    StringBuilder *sb = sb_create();
    view_head(sb, 1);
    
    char form[2048];
    sprintf(form, 
        "<div class='glass p-10 rounded-2xl w-full max-w-md relative z-10'>"
        "<div class='text-center mb-10'><h1 class='text-4xl font-bold mb-2'>Platinum<span class='text-indigo-500'>ERP</span></h1><p class='text-slate-400'>Industrial Grade Management</p></div>"
        "%s"
        "<form action='/auth' method='GET' class='space-y-6'>"
        "<div><label class='text-xs font-bold uppercase text-slate-500'>Username</label><input type='text' name='user' class='w-full bg-slate-800 border border-slate-700 p-3 rounded-lg text-white mt-1' placeholder='admin'></div>"
        "<div><label class='text-xs font-bold uppercase text-slate-500'>Password</label><input type='password' name='pass' class='w-full bg-slate-800 border border-slate-700 p-3 rounded-lg text-white mt-1' placeholder='••••••'></div>"
        "<button class='w-full bg-indigo-600 hover:bg-indigo-500 py-3 rounded-lg font-bold transition shadow-lg shadow-indigo-500/30'>Secure Login</button>"
        "</form></div>"
        "<div class='absolute top-0 left-0 w-full h-full bg-[radial-gradient(circle_at_50%_50%,rgba(99,102,241,0.1),transparent_50%)]'></div>",
        err_msg ? "<div class='bg-red-500/10 border border-red-500/20 text-red-400 p-3 rounded-lg mb-6 text-center text-sm'>Invalid Credentials</div>" : ""
    );
    sb_append(sb, form);
    sb_append(sb, "</body></html>");
    
    http_send_response(sock, 200, "text/html", sb->data, NULL);
    sb_free(sb);
}

void render_dashboard(int sock) {
    Student st[100];
    int n = db_load_students(st);

    StringBuilder *sb = sb_create();
    view_head(sb, 0);
    view_sidebar(sb);

    char stats[1024];
    sprintf(stats, 
        "<div class='grid grid-cols-3 gap-6 mb-8'>"
        "<div class='glass p-6 rounded-2xl border-l-4 border-indigo-500 card-hover'><div>Total Students</div><div class='text-4xl font-bold mt-2'>%d</div></div>"
        "<div class='glass p-6 rounded-2xl border-l-4 border-purple-500 card-hover'><div>Active Subjects</div><div class='text-4xl font-bold mt-2'>4</div></div>"
        "<div class='glass p-6 rounded-2xl border-l-4 border-emerald-500 card-hover'><div>System Health</div><div class='text-4xl font-bold mt-2 text-emerald-400'>100%%</div></div>"
        "</div>", n);
    sb_append(sb, stats);

    sb_append(sb, "<div class='glass p-6 rounded-2xl mb-8'><h3 class='font-bold mb-4 text-indigo-400'>+ Quick Registration</h3><form action='/add_student' class='flex gap-4'><input type='text' name='name' placeholder='Student Name' required class='flex-1 bg-slate-800 border border-slate-700 p-3 rounded-lg'><input type='text' name='roll' placeholder='Roll Number' required class='flex-1 bg-slate-800 border border-slate-700 p-3 rounded-lg'><button class='bg-indigo-600 px-8 rounded-lg font-bold hover:bg-indigo-500 transition'>Register</button></form></div>");

    sb_append(sb, "<div class='glass rounded-2xl overflow-hidden'><table class='w-full text-left'><thead class='bg-slate-800 text-slate-400 uppercase text-xs font-bold'><tr><th class='p-5'>ID</th><th class='p-5'>Name</th><th class='p-5'>Attendance</th><th class='p-5 text-right'>Action</th></tr></thead><tbody class='divide-y divide-slate-800'>");

    char row[2048];
    for(int i=0; i<n; i++) {
        int p=0, t=0;
        for(int j=0; j<4; j++) { p += st[i].subjects[j].present; t += st[i].subjects[j].total; }
        int avg = (t>0) ? (p*100/t) : 0;
        char *col = (avg < 75) ? "text-red-400" : "text-emerald-400";
        
        sprintf(row, 
            "<tr class='hover:bg-slate-800/50 transition cursor-pointer' onclick=\"window.location='/profile?id=%d'\">"
            "<td class='p-5 text-slate-500'>#%d</td>"
            "<td class='p-5 font-bold text-lg'>%s <span class='text-xs text-slate-500 block font-normal'>%s</span></td>"
            "<td class='p-5 font-bold %s'>%d%%</td>"
            "<td class='p-5 text-right text-slate-500'><i class='fas fa-chevron-right'></i></td></tr>",
            st[i].id, st[i].id, st[i].name, st[i].roll, col, avg);
        sb_append(sb, row);
    }
    
    sb_append(sb, "</tbody></table></div></main></div></body></html>");
    http_send_response(sock, 200, "text/html", sb->data, NULL);
    sb_free(sb);
}

void render_schedule(int sock) {
    ClassSlot slots[50];
    int n = db_load_schedule(slots);

    StringBuilder *sb = sb_create();
    view_head(sb, 0);
    view_sidebar(sb);

    sb_append(sb, "<div class='glass p-6 rounded-2xl mb-8'><form action='/add_class' class='flex gap-4 w-full'>"
        "<select name='day' class='bg-slate-800 border border-slate-700 p-3 rounded-lg text-white'><option>Mon</option><option>Tue</option><option>Wed</option><option>Thu</option><option>Fri</option></select>"
        "<input type='text' name='time' placeholder='09:00' class='bg-slate-800 border border-slate-700 p-3 rounded-lg text-white w-24'>"
        "<input type='text' name='title' placeholder='Subject Title' class='flex-1 bg-slate-800 border border-slate-700 p-3 rounded-lg text-white'>"
        "<input type='text' name='room' placeholder='Room' class='bg-slate-800 border border-slate-700 p-3 rounded-lg text-white w-24'>"
        "<button class='bg-purple-600 px-6 rounded-lg font-bold hover:bg-purple-500'>Add Slot</button></form></div>");

    sb_append(sb, "<div class='grid grid-cols-5 gap-6'>");
    char *days[] = {"Mon", "Tue", "Wed", "Thu", "Fri"};
    
    for(int d=0; d<5; d++) {
        char col[4096];
        sprintf(col, "<div class='space-y-4'><div class='text-center text-slate-500 font-bold uppercase tracking-widest text-sm'>%s</div>", days[d]);
        for(int i=0; i<n; i++) {
            if(strcmp(slots[i].day, days[d]) == 0) {
                char card[1024];
                sprintf(card, 
                    "<div class='glass p-4 rounded-xl border-l-2 border-indigo-500 relative group card-hover'>"
                    "<div class='absolute top-2 right-2 opacity-0 group-hover:opacity-100 transition'><a href='/del_class?idx=%d' class='text-slate-500 hover:text-red-400'><i class='fas fa-times'></i></a></div>"
                    "<div class='text-xs text-indigo-400 font-bold'>%s</div>"
                    "<div class='font-bold text-lg leading-tight my-1'>%s</div>"
                    "<div class='text-xs text-slate-500'><i class='fas fa-map-marker-alt mr-1'></i> %s</div>"
                    "</div>",
                    i, slots[i].time, slots[i].title, slots[i].room);
                strcat(col, card);
            }
        }
        strcat(col, "</div>");
        sb_append(sb, col);
    }
    
    sb_append(sb, "</div></main></div></body></html>");
    http_send_response(sock, 200, "text/html", sb->data, NULL);
    sb_free(sb);
}

void render_profile(int sock, int id) {
    Student st[100];
    int n = db_load_students(st);
    int idx = -1;
    for(int i=0; i<n; i++) if(st[i].id == id) idx = i;

    if (idx == -1) { http_redirect(sock, "/", NULL); return; }

    StringBuilder *sb = sb_create();
    view_head(sb, 0);
    view_sidebar(sb);

    char header[512];
    sprintf(header, "<div class='flex items-center gap-6 mb-8'><a href='/' class='w-12 h-12 rounded-full bg-slate-800 flex items-center justify-center hover:bg-slate-700 transition'><i class='fas fa-arrow-left'></i></a><div><h1 class='text-4xl font-bold text-white'>%s</h1><span class='text-slate-400 font-mono'>%s</span></div></div>", st[idx].name, st[idx].roll);
    sb_append(sb, header);

    sb_append(sb, "<div class='grid grid-cols-2 gap-8 mb-8'>");
    
    char card[2048];
    for(int j=0; j<4; j++) {
        int p = st[idx].subjects[j].present;
        int t = st[idx].subjects[j].total;
        int pct = (t>0) ? (p*100/t) : 0;
        char *colors[] = {"indigo", "purple", "pink", "cyan"};
        
        sprintf(card, 
            "<div class='glass p-6 rounded-2xl card-hover relative overflow-hidden'>"
            "<div class='flex justify-between items-start mb-4'>"
            "<div><h3 class='font-bold text-xl text-slate-200'>%s</h3><p class='text-xs text-slate-500 uppercase'>Subject 0%d</p></div>"
            "<div class='text-4xl font-bold text-%s-400'>%d%%</div>"
            "</div>"
            "<div class='w-full bg-slate-800 h-2 rounded-full mb-6'><div class='bg-%s-500 h-2 rounded-full shadow-[0_0_15px_currentColor]' style='width:%d%%'></div></div>"
            "<div class='flex justify-between items-center'>"
            "<span class='text-sm text-slate-400 font-medium'>%d / %d Classes</span>"
            "<div class='flex gap-2'>"
            "<a href='/mark?id=%d&s=%d&t=P' class='w-10 h-10 rounded-lg bg-emerald-500/20 text-emerald-400 flex items-center justify-center hover:bg-emerald-500 hover:text-white transition'><i class='fas fa-check'></i></a>"
            "<a href='/mark?id=%d&s=%d&t=A' class='w-10 h-10 rounded-lg bg-red-500/20 text-red-400 flex items-center justify-center hover:bg-red-500 hover:text-white transition'><i class='fas fa-times'></i></a>"
            "</div></div></div>",
            SUB_NAMES[j], j+1, colors[j], pct, colors[j], pct, p, t, id, j, id, j);
        sb_append(sb, card);
    }
    sb_append(sb, "</div>");
    
    char chart[2048];
    sprintf(chart, 
        "<div class='glass p-8 rounded-2xl'><h3 class='font-bold mb-6 text-xl'>Performance Analytics</h3><canvas id='c' height='80'></canvas></div>"
        "<script>new Chart(document.getElementById('c'),{type:'bar',data:{labels:['Arch','Algo','Math','Lab'],datasets:[{label:'Attendance %%',data:[%d,%d,%d,%d],backgroundColor:['#6366f1','#a855f7','#ec4899','#06b6d4'],borderRadius:6}]},options:{scales:{y:{beginAtZero:true,max:100}},plugins:{legend:{display:false}}}});</script>"
        "</main></div></body></html>",
        (st[idx].subjects[0].total ? st[idx].subjects[0].present*100/st[idx].subjects[0].total : 0),
        (st[idx].subjects[1].total ? st[idx].subjects[1].present*100/st[idx].subjects[1].total : 0),
        (st[idx].subjects[2].total ? st[idx].subjects[2].present*100/st[idx].subjects[2].total : 0),
        (st[idx].subjects[3].total ? st[idx].subjects[3].present*100/st[idx].subjects[3].total : 0));
    sb_append(sb, chart);

    http_send_response(sock, 200, "text/html", sb->data, NULL);
    sb_free(sb);
}

void handle_client(int sock) {
    char buf[4096] = {0};
    if (recv(sock, buf, 4095, 0) <= 0) { close(sock); return; }

    int is_auth = (strstr(buf, "Cookie: sess=admin") != NULL);

    if (strstr(buf, "GET /auth")) {
        if (strstr(buf, "pass=" ADMIN_PASS)) http_redirect(sock, "/", "Set-Cookie: sess=admin; Path=/");
        else render_login(sock, "1");
    }
    else if (strstr(buf, "GET /logout")) {
        http_redirect(sock, "/", "Set-Cookie: sess=; Path=/; Max-Age=0");
    }
    else if (!is_auth) {
        render_login(sock, NULL);
    }
    else if (strstr(buf, "GET /add_student")) {
        char *p1 = strstr(buf, "name="); char *p2 = strstr(buf, "roll=");
        if(p1 && p2) {
            char raw_n[64], raw_r[32], n[64], r[32];
            sscanf(p1+5, "%[^&]", raw_n); sscanf(p2+5, "%[^ ]", raw_r);
            url_decode(n, raw_n); url_decode(r, raw_r);
            Student st[100]; int c = db_load_students(st);
            if (c < 100) {
                st[c].id = 1001 + c; strcpy(st[c].name, n); strcpy(st[c].roll, r);
                for(int k=0;k<4;k++) { st[c].subjects[k].present=0; st[c].subjects[k].total=0; }
                db_save_students(st, c+1);
            }
        }
        http_redirect(sock, "/", NULL);
    }
    else if (strstr(buf, "GET /add_class")) {
        char *p1=strstr(buf, "day="); char *p2=strstr(buf, "time=");
        char *p3=strstr(buf, "title="); char *p4=strstr(buf, "room=");
        if(p1 && p2 && p3 && p4) {
            ClassSlot s[50]; int c = db_load_schedule(s);
            if (c < 50) {
                char t[64];
                sscanf(p1+4, "%[^&]", s[c].day);
                sscanf(p2+5, "%[^&]", t); url_decode(s[c].time, t);
                sscanf(p3+6, "%[^&]", t); url_decode(s[c].title, t);
                sscanf(p4+5, "%[^ ]", t); url_decode(s[c].room, t);
                db_save_schedule(s, c+1);
            }
        }
        http_redirect(sock, "/schedule", NULL);
    }
    else if (strstr(buf, "GET /mark")) {
        int id = atoi(strstr(buf, "id=")+3);
        int sub = atoi(strstr(buf, "s=")+2);
        char type = strstr(buf, "t=")[2];
        Student st[100]; int c = db_load_students(st);
        for(int i=0; i<c; i++) {
            if(st[i].id == id) {
                if(type=='P') st[i].subjects[sub].present++;
                st[i].subjects[sub].total++; break;
            }
        }
        db_save_students(st, c);
        char loc[64]; sprintf(loc, "/profile?id=%d", id);
        http_redirect(sock, loc, NULL);
    }
    else if (strstr(buf, "GET /del_class")) {
        int idx = atoi(strstr(buf, "idx=")+4);
        ClassSlot s[50], ns[50]; int c = db_load_schedule(s); int nc=0;
        for(int i=0; i<c; i++) if(i!=idx) ns[nc++] = s[i];
        db_save_schedule(ns, nc);
        http_redirect(sock, "/schedule", NULL);
    }
    else if (strstr(buf, "GET /schedule")) render_schedule(sock);
    else if (strstr(buf, "GET /profile")) { int id=atoi(strstr(buf, "id=")+3); render_profile(sock, id); }
    else render_dashboard(sock);

    shutdown(sock, SHUT_RDWR);
    close(sock);
}

int main() {
    int server_fd, new_socket;
    struct sockaddr_in address;
    int opt = 1;
    int addrlen = sizeof(address);

    if ((server_fd = socket(AF_INET, SOCK_STREAM, 0)) == 0) { perror("Socket failed"); exit(1); }
    setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));
    address.sin_family = AF_INET; address.sin_addr.s_addr = INADDR_ANY; address.sin_port = htons(PORT);

    if (bind(server_fd, (struct sockaddr *)&address, sizeof(address)) < 0) { perror("Bind failed"); exit(1); }
    if (listen(server_fd, 10) < 0) { perror("Listen failed"); exit(1); }

    printf("\n>>> PLATINUM SERVER ONLINE <<<\n");
    printf("Access: http://localhost:%d\n", PORT);
    printf("Login:  admin / %s\n\n", ADMIN_PASS);

    while (1) {
        if ((new_socket = accept(server_fd, (struct sockaddr *)&address, (socklen_t*)&addrlen)) >= 0) {
            handle_client(new_socket);
        }
    }
    return 0;
}
