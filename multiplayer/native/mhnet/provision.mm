#import <Foundation/Foundation.h>
#include "provision.hpp"
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <cerrno>
// Missing-only, atomic publication. Never edits an existing file (even invalid files).
void mhnet_provision_missing(const std::string& documents) {
    @autoreleasepool {
        NSString *dir = [[NSString stringWithUTF8String:documents.c_str()] stringByAppendingPathComponent:@"MHNetConfig"];
        if (![[NSFileManager defaultManager] createDirectoryAtPath:dir withIntermediateDirectories:YES attributes:@{NSFilePosixPermissions:@0700} error:nil]) return;
        struct stat existing{};
        const bool existingConfig = lstat([[dir stringByAppendingPathComponent:@"mhnet.json"] fileSystemRepresentation], &existing) == 0;
        for (NSString *name in @[@"mhnet.json", @"servers.json"]) {
            NSString *dst = [dir stringByAppendingPathComponent:name];
            struct stat st{};
            if (lstat(dst.fileSystemRepresentation, &st) == 0 || errno != ENOENT) continue;
            NSString *src = [[[NSBundle mainBundle] resourcePath] stringByAppendingPathComponent:[@"MHNetConfig" stringByAppendingPathComponent:name]];
            NSData *data = [NSData dataWithContentsOfFile:src];
            // An existing installation with no profile store previously selected legacy LAN.
            // Preserve that selection rather than introducing an internet default on upgrade.
            if (existingConfig && [name isEqualToString:@"servers.json"])
                data=[@"{\"schema\":1,\"selected\":\"lan\",\"custom\":[]}" dataUsingEncoding:NSUTF8StringEncoding];
            if (!data || data.length > 65536) continue;
            std::string temp = std::string(dir.fileSystemRepresentation) + "/.mhnet-provision-XXXXXX";
            int fd = mkstemp(temp.data()); if (fd < 0) continue;
            bool ok = fchmod(fd,0600) == 0; std::size_t done=0;
            while (ok && done < data.length) {
                ssize_t n=write(fd, static_cast<const unsigned char*>(data.bytes)+done, data.length-done);
                if (n < 0 && errno == EINTR) continue;
                if (n <= 0) { ok=false; break; } done+=static_cast<std::size_t>(n);
            }
            if (ok) ok=fsync(fd)==0;
            if (close(fd)!=0) ok=false;
            if (ok) (void)link(temp.c_str(),dst.fileSystemRepresentation); // EEXIST preserves a concurrent winner.
            unlink(temp.c_str()); // Only our temporary config, never diagnostic evidence.
        }
    }
}
