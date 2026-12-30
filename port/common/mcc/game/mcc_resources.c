/* MCC resource cache reader. The on-disk header and twelve-byte entries, the
 * table kept in memory and the lookups in it are the game's one resource map
 * reader's (content_resource_map.h); MCC's own rules for them, and its files
 * and shared sets, are here. */
#ifndef HALO_MCC
#include "../../../linux/include/halo_port_features.h"
#endif
#if !defined(HALO_MCC) || HALO_MCC /* Halo MCC maps (halo_port_features.h, above): a console builds this to nothing */
#include "../../../linux/game/mcc_runtime.h"
#include "../../../linux/game/mcc_loading.h"
#include "../../../linux/game/mcc_resources.h"
#include "../../../linux/game/mcc_identity.h"
#include "../../../linux/game/content_sha256.h"
#include "../../../linux/game/mcc_package.h"
#include "../../../linux/game/mcc_errors.h"
#include "cseries.h"
#include "errors.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include "../../../linux/game/mcc_host_memory.h"
#include "../../../linux/game/content_resource_map.h"
unsigned long system_milliseconds(void);

/* Logging includes the game's allocation macros. This reader owns libc
 * allocations (including calloc), so keep their original matching frees. */
#undef malloc
#undef free

#define MCC_RESOURCE_METADATA_LIMIT 0x1000000u
struct mcc_resource_file {
    FILE *stream;
    /* (its entries in the order of where they are, and its names) */
    struct content_resource_table table;
    uint32_t data_bytes;
    /* port: the package's own file, not one of MCC's shared sets
     * (mcc_resource_read_from's read by position) */
    int own;
    char path[128];
};
/* port: each type's file, and (a Workshop item's "InheritSharedFiles":
"FromMCC") MCC's shared sets its file leaves the rest of its references to:
the singleplayer set, then the multiplayer set */
struct mcc_resources { struct mcc_resource_file files[2]; struct mcc_resource_file shared[2][2]; };

static void mcc_resource_close(struct mcc_resource_file *file)
{
    if (file->stream) fclose(file->stream);
    free(file->table.paths);free(file->table.entries);memset(file,0,sizeof(*file));
}

static int mcc_resource_open(struct mcc_resource_file *file,unsigned type,char const *level,char const *explicit_path,
    char *reason,size_t reason_size)
{
    unsigned char header[CONTENT_RESOURCE_HEADER_SIZE],entry[CONTENT_RESOURCE_ENTRY_SIZE];
    struct content_resource_header map;
    uint32_t names,index,count,names_bytes,i;
    long length;
    char path[128];
    if (explicit_path) {
        snprintf(path,sizeof(path),"%s",explicit_path);errno=0;file->stream=fopen(path,"rb");
    } else file->stream=mcc_package_resource_open(level,type,path);
    if (!file->stream) {
        if (errno==ENOENT) return -1;
        error(_error_silent,"mcc resources: cannot open %s (required by %s)",path,level);
        if (reason && reason_size) snprintf(reason,reason_size,
            "Cannot read %s. Check access to this MCC resource.",type==1 ? "bitmaps.map" : "sounds.map");
        return 0;
    }
    if (fseek(file->stream,0,SEEK_END) || (length=ftell(file->stream))<16 ||
        fseek(file->stream,0,SEEK_SET) || fread(header,1,16,file->stream)!=16) goto failed;
    content_resource_header_read(header,&map);
    names=map.paths_offset;index=map.table_offset;count=map.count;
    if (map.type!=type || names<CONTENT_RESOURCE_HEADER_SIZE || !count ||
        count>MCC_RESOURCE_METADATA_LIMIT/sizeof(*file->table.entries) ||
        !content_resource_header_within(&map,(uint32_t)length)) goto failed;
    names_bytes=index-names;
    if (!names_bytes || names_bytes>MCC_RESOURCE_METADATA_LIMIT) goto failed;
    file->table.paths=malloc(names_bytes+1);file->table.entries=malloc(count*sizeof(*file->table.entries));
    if (!file->table.paths || !file->table.entries) {
        if (reason && reason_size) snprintf(reason,reason_size,"Not enough memory to inspect MCC resources. Close other applications.");
        goto failed;
    }
    if (fseek(file->stream,(long)names,SEEK_SET) ||
        fread(file->table.paths,1,names_bytes,file->stream)!=names_bytes) goto failed;
    file->table.paths[names_bytes]=0;
    file->table.paths_size=names_bytes;
    for (i=0;i<count;i++) {
        struct content_resource_entry *item=&file->table.entries[i];
        if (fread(entry,1,sizeof(entry),file->stream)!=sizeof(entry)) goto failed;
        content_resource_entry_read(entry,item);
        if (item->path_offset>=names_bytes || !memchr(file->table.paths+item->path_offset,0,
            names_bytes-item->path_offset<320 ? names_bytes-item->path_offset : 320) ||
            item->offset<16 || item->offset>names || item->size>names-item->offset) goto failed;
    }
    file->table.count=count;
    file->data_bytes=names;
    qsort(file->table.entries,count,sizeof(*file->table.entries),content_resource_offset_compare);
    strcpy(file->path,path);
    file->own=!mcc_package_shared_resource(path,type);
    return 1;
failed:
    error(_error_silent,"mcc resources: invalid resource file %s (required by %s)",path,level);
    if (reason && reason_size && !reason[0]) snprintf(reason,reason_size,
        "MCC %s is invalid or unreadable. Reinstall the matching resource.",type==1 ? "bitmaps.map" : "sounds.map");
    mcc_resource_close(file);return 0;
}

static struct mcc_resource_file *mcc_resource_get(struct mcc_runtime *runtime,unsigned type)
{
    struct mcc_resources *resources;
    struct mcc_resource_file *file;
    if (!runtime || type<1 || type>2) return NULL;
    resources=runtime->resources;
    if (!resources) {
        resources=calloc(1,sizeof(*resources));
        if (!resources) return NULL;
        runtime->resources=resources;
    }
    file=&resources->files[type-1];
    if (!file->stream && mcc_resource_open(file,type,runtime->level_name,NULL,NULL,0)!=1) return NULL;
    return file;
}

static int mcc_resource_read_from(struct mcc_resource_file *file,char const *name,
    uint32_t offset,uint32_t bytes,void *out,char const *group_name,int shared);

static int mcc_resource_read(struct mcc_resource_file *file,char const *name,
    uint32_t offset,uint32_t bytes,void *out,char const *group_name)
{
    return mcc_resource_read_from(file,name,offset,bytes,out,group_name,0);
}

/* port: (shared) a read from one of MCC's shared sets for a Workshop item's
map: a group of the size read is taken whole wherever the set has it (the
item's offsets are of its own file's layout, not the set's) */
static int mcc_resource_read_from(struct mcc_resource_file *file,char const *name,
    uint32_t offset,uint32_t bytes,void *out,char const *group_name,int shared)
{
    long index;
    uint32_t i;
    struct content_resource_entry const *found=NULL;
    if (!name || !bytes || offset<16 || offset>file->data_bytes || bytes>file->data_bytes-offset) return 0;
    index=content_resource_find_only(&file->table,name,strcmp);
    if (index==-2) return 0;
    if (index>=0) {
        found=&file->table.entries[index];
        /* Only whole, uniquely named members may be relocated. */
        if (bytes>found->size || (offset!=found->offset && bytes!=found->size)) return 0;
        offset=found->offset;
    } else {
        /* Grouped MCC resources require the original, bounded slice. */
        index=group_name ? content_resource_find_only(&file->table,group_name,strcmp) : -1;
        if (index==-2) return 0;
        if (index>=0) found=&file->table.entries[index];
        if (!found) {
            /* port: neither its name nor its group's in the file: a map
             * built after a tag was renamed or moved has its data stored
             * under another tag's name, at the very offset and size it asks
             * for, and MCC reads by offset ("Bigass Autumn"'s sprint sounds).
             * The one member that starts exactly there is taken, whole when
             * checked (a decoder may read less of it, the raw size), in the
             * package's own file only: a shared set's bytes at that place
             * are another map's */
            if (shared || !file->own) return 0;
            i=content_resource_first_at(file->table.entries,file->table.count,offset);
            if (i>=file->table.count || file->table.entries[i].offset!=offset ||
                (i+1<file->table.count && file->table.entries[i+1].offset==offset)) return 0;
            found=&file->table.entries[i];
            if (out ? bytes>found->size : bytes!=found->size) return 0;
        }
        else if (shared && bytes==found->size) offset=found->offset;
        else if (!content_resource_holds(found,offset,bytes)) return 0;
    }
    return !out || (!fseek(file->stream,(long)offset,SEEK_SET) && fread(out,1,bytes,file->stream)==bytes);
}

int mcc_resources_read(struct mcc_runtime *runtime,unsigned type,char const *name,
    uint32_t offset,uint32_t bytes,void *out,char const *group_name)
{
    struct mcc_resource_file *file=mcc_resource_get(runtime,type);
    struct mcc_resources *resources=runtime ? runtime->resources : NULL;
    int set;
    if (file && out && mcc_resource_read(file,name,offset,bytes,out,group_name)) return 1;
    /* port: (a reference the item's file leaves to MCC's shared sets) */
    for (set=0;resources && out && set<2;set++) if (resources->shared[type-1][set].stream &&
        mcc_resource_read_from(&resources->shared[type-1][set],name,offset,bytes,out,group_name,1)) return 1;
    return 0;
}

struct mcc_resource_probe {struct mcc_resource_file *file;unsigned type;struct mcc_resource_file *shared;};
static int mcc_resource_check(void *context,struct mcc_resource_reference const *ref)
{
    struct mcc_resource_probe *probe=context;
    char name[288],group[288];
    if (ref->type!=probe->type) return 1;
    if (strlen(ref->tag_name)>255) return 0;
    if (ref->type==1) snprintf(name,sizeof(name),"%s_%lu",ref->tag_name,(unsigned long)ref->first);
    else snprintf(name,sizeof(name),"%s__%lu__%lu",ref->tag_name,(unsigned long)ref->first,(unsigned long)ref->second);
    snprintf(group,sizeof(group),"%s%s",ref->tag_name,ref->type==1 ? "__pixels" : "__permutations");
    return mcc_resource_read(probe->file,name,ref->offset,ref->bytes,NULL,group) ||
        (probe->shared && ((probe->shared[0].stream && mcc_resource_read_from(&probe->shared[0],name,ref->offset,ref->bytes,NULL,group,1)) ||
         (probe->shared[1].stream && mcc_resource_read_from(&probe->shared[1],name,ref->offset,ref->bytes,NULL,group,1))));
}

static int mcc_resource_equal(FILE *a,FILE *b)
{
    unsigned char left[16384],right[16384];
    size_t n,m;
    if (fseek(a,0,SEEK_SET) || fseek(b,0,SEEK_SET)) return 0;
    do {
        n=fread(left,1,sizeof(left),a);m=fread(right,1,sizeof(right),b);
        mcc_loading_pulse();
        if (n!=m || memcmp(left,right,n)) return 0;
    } while (n);
    return !ferror(a) && !ferror(b);
}

/* chester (GulchCE): (paths) the local files a check matched against the
host's SHA-256, one per resource type: exactly those are used, never
another set in their place */
int mcc_resources_select_paths(struct mcc_runtime *runtime,void *raw,char const paths[2][128])
{
    struct mcc_resources *resources;
    unsigned type;
    if (!runtime || runtime->resources) return 0;
    if (!runtime->report.external_bitmap_count && !runtime->report.external_sound_count) return 1;
    resources=calloc(1,sizeof(*resources));
    if (!resources) {
        snprintf(runtime->failure,sizeof(runtime->failure),"Not enough memory to check the required MCC resources.");
        return 0;
    }
    runtime->resources=resources;
    for (type=1;type<=2;type++) {
        struct mcc_resource_file *selected=&resources->files[type-1];
        struct mcc_resource_probe probe;
        int status,set;
        if (!(type==1 ? runtime->report.external_bitmap_count : runtime->report.external_sound_count)) continue;
        probe.type=type;probe.file=selected;probe.shared=NULL;
        /* Explicit package and legacy root files are authoritative. */
        status=mcc_resource_open(selected,type,runtime->level_name,paths ? paths[type-1] : NULL,
            runtime->failure,sizeof(runtime->failure));
        if (!status || (paths && status<0)) return 0;
        if (status==1) {
            /* port: a Workshop item's own file, with the rest of its references
             * in MCC's shared sets ("InheritSharedFiles": "FromMCC": Aerial's
             * h1_spillway's flag base is the singleplayer set's) */
            if (!(paths && mcc_package_shared_resource(selected->path,type)) &&
                !mcc_cache_visit_resources(raw,&runtime->report,mcc_resource_check,&probe)) {
                static char const *const folders[]={"maps_mcc","mcc_maps"};
                struct mcc_resource_file *shared=resources->shared[type-1];
                int folder;
                for (set=0;set<2;set++) for (folder=0;folder<2 && !shared[set].stream;folder++) {
                    char path[128];
                    snprintf(path,sizeof(path),"%s/_shared/%s/%s.map",folders[folder],set ? "multiplayer" : "singleplayer",
                        type==1 ? "bitmaps" : "sounds");
                    if (mcc_resource_open(&shared[set],type,runtime->level_name,path,NULL,0)!=1) mcc_resource_close(&shared[set]);
                }
                probe.shared=shared;
                if ((shared[0].stream || shared[1].stream) &&
                    mcc_cache_visit_resources(raw,&runtime->report,mcc_resource_check,&probe)) {
                    error(_error_silent,"mcc resources: %s completed by MCC's shared %s%s%s (required by %s)",selected->path,
                        shared[0].stream ? shared[0].path : "",shared[0].stream && shared[1].stream ? " and " : "",
                        shared[1].stream ? shared[1].path : "",runtime->level_name);
                } else {
                    mcc_resource_close(&shared[0]);mcc_resource_close(&shared[1]);
                    probe.shared=NULL;
                }
            }
            if (!probe.shared && !mcc_cache_visit_resources(raw,&runtime->report,mcc_resource_check,&probe)) {
                error(_error_silent,"mcc resources: %s does not satisfy every external reference in %s",selected->path,runtime->level_name);
                snprintf(runtime->failure,sizeof(runtime->failure),
                    "%s does not match. Install the matching MCC package resource.",type==1 ? "bitmaps.map" : "sounds.map");
                return 0;
            }
        } else for (set=1;set<MCC_PACKAGE_BASE_SETS;set++) {
            struct mcc_resource_file candidate;
            char path[128];
            memset(&candidate,0,sizeof(candidate));
            if (!mcc_package_base_resource_path(type,(unsigned)set,path)) return 0;
            status=mcc_resource_open(&candidate,type,runtime->level_name,path,runtime->failure,sizeof(runtime->failure));
            if (!status) return 0;
            if (status<0) continue;
            probe.file=&candidate;
            if (mcc_cache_visit_resources(raw,&runtime->report,mcc_resource_check,&probe)) {
                if (selected->stream && !mcc_resource_equal(selected->stream,candidate.stream)) {
                    error(_error_silent,"mcc resources: ambiguous shared %s for %s; put the intended file beside the level",
                        type==1 ? "bitmaps.map" : "sounds.map",runtime->level_name);
                    snprintf(runtime->failure,sizeof(runtime->failure),
                        "Shared %s is ambiguous. Put the intended file beside the level.",
                        type==1 ? "bitmaps.map" : "sounds.map");
                    mcc_resource_close(&candidate);return 0;
                }
                if (!selected->stream) {*selected=candidate;memset(&candidate,0,sizeof(candidate));}
            }
            mcc_resource_close(&candidate);
        }
        if (!selected->stream) {
            error(_error_silent,"mcc resources: no complete matching %s for %s; check the package and MCC shared folders",
                type==1 ? "bitmaps.map" : "sounds.map",runtime->level_name);
            snprintf(runtime->failure,sizeof(runtime->failure),
                "No matching %s. Install its MCC package resources beside the level.",
                type==1 ? "bitmaps.map" : "sounds.map");
            return 0;
        }
        error(_error_silent,"mcc resources: using %s (required by %s)",selected->path,runtime->level_name);
    }
    return 1;
}

int mcc_resources_select(struct mcc_runtime *runtime,void *raw)
{
    return mcc_resources_select_paths(runtime,raw,NULL);
}

/* chester (GulchCE): each type's distinct local files that satisfy the map,
in the loader's order. A package's own file is the only choice, and a broken
one fails before any base set is tried. */
static int mcc_resources_candidates(struct mcc_runtime *runtime,void *raw,
    struct mcc_resource_candidates *choices)
{
    unsigned type,set,i;
    memset(choices,0,sizeof(*choices));
    for (type=1;type<=2;type++) {
        unsigned *count=&choices->count[type-1];
        if (!(type==1 ? runtime->report.external_bitmap_count : runtime->report.external_sound_count)) {
            *count=1;
            continue;
        }
        for (set=0;set<MCC_PACKAGE_BASE_SETS;set++) {
            struct mcc_resource_file file;
            struct mcc_resource_probe probe;
            char path[128];
            int authoritative,valid;
            if (!mcc_package_resource_candidate(runtime->level_name,type,set,path)) {
                snprintf(runtime->failure,sizeof(runtime->failure),
                    "Cannot read %s. Check access to this MCC resource.",type==1 ? "bitmaps.map" : "sounds.map");
                return 0;
            }
            authoritative=!mcc_package_shared_resource(path,type);
            for (i=0;i<*count;i++) if (!strcmp(path,choices->paths[type-1][i])) break;
            if (i<*count) continue;
            memset(&file,0,sizeof(file));
            runtime->failure[0]=0;
            valid=mcc_resource_open(&file,type,runtime->level_name,path,runtime->failure,sizeof(runtime->failure));
            if (valid==1) {
                probe.type=type;probe.file=&file;probe.shared=NULL;
                valid=mcc_cache_visit_resources(raw,&runtime->report,mcc_resource_check,&probe);
                /* (a Workshop item's own file may lean on MCC's shared sets: its
                 * selection checks that, so it stays the choice here) */
                if (!valid && authoritative) valid=1;
            } else valid=0;
            mcc_resource_close(&file);
            if (valid) strcpy(choices->paths[type-1][(*count)++],path);
            if (authoritative) {
                if (!valid) return 0;
                break;
            }
        }
        if (!*count) {
            if (!runtime->failure[0]) snprintf(runtime->failure,sizeof(runtime->failure),
                "No matching %s. Install its MCC package resources beside the level.",type==1 ? "bitmaps.map" : "sounds.map");
            return 0;
        }
    }
    runtime->failure[0]=0;
    return 1;
}


void mcc_resources_dispose(struct mcc_runtime *runtime)
{
    struct mcc_resources *resources=runtime->resources;
    if (!resources) return;
    mcc_resource_close(&resources->files[0]);mcc_resource_close(&resources->files[1]);
    mcc_resource_close(&resources->shared[0][0]);mcc_resource_close(&resources->shared[0][1]);
    mcc_resource_close(&resources->shared[1][0]);mcc_resource_close(&resources->shared[1][1]);
    free(resources);runtime->resources=NULL;
}
int mcc_resources_checksum(struct mcc_runtime *runtime,unsigned resources,uint32_t *checksum)
{
    unsigned char buffer[32768];
    uint32_t table[256],crc,i,j;
    unsigned type;
    size_t bytes,k;
    FILE *file;
    struct mcc_resource_file *selected;
    if (!runtime || !checksum || (resources&~3u)) return 0;
    crc=~runtime->report.identity.checksum;
    /* Self-contained maps neither open nor fingerprint unrelated resources. */
    if (!resources) { *checksum=runtime->report.identity.checksum ? runtime->report.identity.checksum : 1;return 1; }
    for (i=0;i<256;i++) {
        uint32_t value=i;
        for (j=0;j<8;j++) value=(value>>1)^(0xEDB88320u & (0u-(value&1u)));
        table[i]=value;
    }
    for (type=1;type<=2;type++) {
        if (!(resources&(1u<<(type-1)))) continue;
        selected=mcc_resource_get(runtime,type);
        if (!selected) return 0;
        file=selected->stream;
        if (fseek(file,0,SEEK_SET)) return 0;
        /* Fingerprint the selected contents, not their installation location. */
        crc=(crc>>8)^table[(crc^type)&255];
        while ((bytes=fread(buffer,1,sizeof(buffer),file))!=0) {
            for (k=0;k<bytes;k++) crc=(crc>>8)^table[(crc^buffer[k])&255];
            mcc_loading_pulse();
        }
        if (ferror(file)) return 0;
        crc=(crc>>8)^table[(crc^0xff)&255];
    }
    *checksum=~crc;
    if (!*checksum) *checksum=1; /* Zero means no comparison in native admission. */
    return 1;
}

/* Length/type framing keeps file boundaries distinct without including paths. */
static void mcc_fingerprint_file_header(struct content_sha256 *hash, unsigned type, uint64_t size)
{
    unsigned char header[9];
    unsigned i;
    header[0]=(unsigned char)type;
    for (i=0;i<8;i++) header[i+1]=(unsigned char)(size>>(i*8));
    content_sha256_add(hash,header,sizeof(header));
}

int mcc_resources_fingerprint(struct mcc_runtime *runtime,unsigned char digest[32])
{
    struct content_sha256 hash;
    unsigned char buffer[32768];
    uint32_t offset,bytes;
    unsigned type;
    struct mcc_resource_file *resource;
    long size;
    if (!runtime || !runtime->source.read || runtime->source.size>0x7fffffffu) return 0;
    content_sha256_begin(&hash);
    content_sha256_add(&hash,"GulchCE MCC content v1",sizeof("GulchCE MCC content v1")-1);
    mcc_fingerprint_file_header(&hash,0,runtime->source.size);
    for (offset=0;offset<runtime->source.size;offset+=bytes) {
        bytes=(uint32_t)(runtime->source.size-offset);
        if (bytes>sizeof(buffer)) bytes=sizeof(buffer);
        if (!runtime->source.read(runtime->source.context,offset,bytes,buffer)) return 0;
        content_sha256_add(&hash,buffer,(int)bytes);
        mcc_loading_pulse();
    }
    for (type=1;type<=2;type++) {
        if (!(type==1 ? runtime->report.external_bitmap_count : runtime->report.external_sound_count)) continue;
        resource=mcc_resource_get(runtime,type);
        if (!resource || fseek(resource->stream,0,SEEK_END) ||
            (size=ftell(resource->stream))<0 || fseek(resource->stream,0,SEEK_SET)) return 0;
        mcc_fingerprint_file_header(&hash,type,(uint32_t)size);
        for (offset=0;offset<(uint32_t)size;offset+=bytes) {
            bytes=(uint32_t)size-offset;
            if (bytes>sizeof(buffer)) bytes=sizeof(buffer);
            if (fread(buffer,1,bytes,resource->stream)!=bytes) return 0;
            content_sha256_add(&hash,buffer,(int)bytes);
            mcc_loading_pulse();
        }
    }
    content_sha256_end(&hash,digest);
    return 1;
}

static int mcc_resources_inspect(char const *name,struct mcc_cache_source const *source,
    uint32_t *checksum,unsigned char *digest,char *reason,size_t reason_size)
{
    struct mcc_runtime runtime;
    unsigned char header[MCC_CACHE_HEADER_BYTES];
    struct mcc_cache_identity identity;
    void *raw=NULL;
    int ok=0;
    enum mcc_cache_status status=MCC_CACHE_READ_FAILED;
    char const *problem="The map could not be inspected. Check that its complete file is accessible.";
    if (reason && reason_size) reason[0]=0;
    memset(&runtime,0,sizeof(runtime));
    if (!source || !source->read || !mcc_package_name(name,runtime.level_name) ||
        !source->read(source->context,0,sizeof(header),header)) goto done;
    status=mcc_cache_identify(header,sizeof(header),source->size,&identity);
    problem=mcc_status_explanation(status);
    if (status!=MCC_CACHE_OK) goto done;
    raw=malloc(identity.tag_data_size);
    problem=mcc_status_explanation(MCC_CACHE_NO_MEMORY);
    if (!raw) goto done;
    runtime.source=*source;
    status=mcc_cache_load(source,raw,identity.tag_data_size,&runtime.report);
    problem=mcc_status_explanation(status);
    if (status!=MCC_CACHE_OK) goto done;
    /* (a joined game's base resources: the sets that matched the host's SHA-256) */
    {
        char chosen[2][128];
        ok=mcc_resources_select_paths(&runtime,raw,
            mcc_identity_resources(name,chosen) ? (char const (*)[128])chosen : NULL);
    }
    problem="The required MCC resources could not be checked. See debug.txt for the failing check.";
    if (ok && digest) ok=mcc_resources_fingerprint(&runtime,digest);
    if (ok && checksum) ok=mcc_resources_checksum(&runtime,
        (runtime.report.external_bitmap_count ? 1u : 0u)|(runtime.report.external_sound_count ? 2u : 0u),checksum);
done:
    if (!ok && reason && reason_size) snprintf(reason,reason_size,"%s",runtime.failure[0] ? runtime.failure : problem);
    mcc_resources_dispose(&runtime);free(raw);
    return ok;
}

int mcc_resources_probe_explain(char const *name,struct mcc_cache_source const *source,
    uint32_t *checksum,char *reason,size_t size)
{
    return mcc_resources_inspect(name,source,checksum,NULL,reason,size);
}

/* chester (GulchCE): the host's SHA-256 decides between this machine's base
resource sets. Every distinct usable combination is fingerprinted, the
loader's own order first; paths gets the one that matches. 1 for a match,
0 for none, -1 when the map or a resource can't be read (reason says why). */
int mcc_resources_fingerprint_match(char const *name,struct mcc_cache_source const *source,
    unsigned char const expected[32],char paths[2][128],char *reason,size_t reason_size)
{
    struct mcc_runtime runtime;
    struct mcc_resource_candidates choices;
    unsigned char header[MCC_CACHE_HEADER_BYTES],actual[32];
    struct mcc_cache_identity identity;
    void *raw=NULL;
    unsigned index,combinations;
    int result=-1;
    enum mcc_cache_status status=MCC_CACHE_READ_FAILED;
    if (reason && reason_size) reason[0]=0;
    memset(&runtime,0,sizeof(runtime));
    if (!source || !source->read || !mcc_package_name(name,runtime.level_name) ||
        !source->read(source->context,0,sizeof(header),header)) goto done;
    status=mcc_cache_identify(header,sizeof(header),source->size,&identity);
    if (status!=MCC_CACHE_OK) goto done;
    raw=malloc(identity.tag_data_size);
    status=MCC_CACHE_NO_MEMORY;
    if (!raw) goto done;
    runtime.source=*source;
    status=mcc_cache_load(source,raw,identity.tag_data_size,&runtime.report);
    if (status!=MCC_CACHE_OK || !mcc_resources_candidates(&runtime,raw,&choices)) goto done;
    combinations=choices.count[0]*choices.count[1];
    result=0;
    for (index=0;index<combinations;index++) {
        char selection[2][128];
        int ok;
        strcpy(selection[0],choices.paths[0][index%choices.count[0]]);
        strcpy(selection[1],choices.paths[1][index/choices.count[0]]);
        mcc_resources_dispose(&runtime);
        runtime.failure[0]=0;
        ok=mcc_resources_select_paths(&runtime,raw,(char const (*)[128])selection) &&
            mcc_resources_fingerprint(&runtime,actual);
        if (ok && !memcmp(actual,expected,32)) {
            if (combinations>1) error(_error_silent,"mcc resources: %s matched the host with %s and %s",
                runtime.level_name,selection[0][0] ? selection[0] : "(no bitmaps)",
                selection[1][0] ? selection[1] : "(no sounds)");
            if (paths) memcpy(paths,selection,sizeof(selection));
            result=1;
            break;
        }
    }
done:
    if (result<0 && reason && reason_size) snprintf(reason,reason_size,"%s",
        runtime.failure[0] ? runtime.failure : mcc_status_explanation(status));
    mcc_resources_dispose(&runtime);free(raw);
    return result;
}

#include "../../../linux/game/mcc_resource_check.inl"
#endif /* HALO_MCC */
