#import <UIKit/UIKit.h>
#include "settings_panel.hpp"
#include "mhnet/server_profile.hpp"
#include <atomic>
#include <cstdio>
#include <mutex>
using namespace mhnet;
using namespace mhnet::native;
namespace {
NSString *configPath, *directory, *bundlePath;
std::atomic<unsigned> observedHall{0};
std::mutex settingsMutex;
bool (*canPresent)() = nullptr;
NSString *const enabledKey = @"MHNetSettingsSelectionEnabled";
OfficialServerList serverList() {
    OfficialServerList list;
    if (load_ppsspp_server_list([[directory stringByAppendingPathComponent:@"official-servers.json"] fileSystemRepresentation], list) != ConfigStatus::ok)
        load_ppsspp_server_list([bundlePath fileSystemRepresentation], list);
    return list;
}
NSMutableDictionary *configuration() {
    NSData *data = [NSData dataWithContentsOfFile:configPath];
    id value = data ? [NSJSONSerialization JSONObjectWithData:data options:NSJSONReadingMutableContainers error:nil] : nil;
    return [value isKindOfClass:[NSDictionary class]] ? [[value mutableCopy] autorelease] : nil;
}
void message(UIViewController *vc, NSString *text) {
    UIAlertController *a = [UIAlertController alertControllerWithTitle:@"MHNet" message:text preferredStyle:UIAlertControllerStyleAlert];
    [a addAction:[UIAlertAction actionWithTitle:@"OK" style:UIAlertActionStyleDefault handler:nil]];
    [vc presentViewController:a animated:YES completion:nil];
}
}
@interface MHNetSettings : UITableViewController <UIGestureRecognizerDelegate>
@end
@implementation MHNetSettings {
    ProfileStore store;
    OfficialServerList official;
    unsigned selectedHall;
    BOOL refreshing;
}
- (void)viewDidLoad {
    [super viewDidLoad]; self.title = @"MHNet";
    self.navigationItem.rightBarButtonItem = [[[UIBarButtonItem alloc] initWithBarButtonSystemItem:UIBarButtonSystemItemDone target:self action:@selector(done)] autorelease];
    ConfigStatus st = load_profile_store([[directory stringByAppendingPathComponent:@"servers.json"] fileSystemRepresentation], store);
    if (st != ConfigStatus::ok && st != ConfigStatus::missing) { message(self, @"The profile file is invalid. Repair it before saving settings."); self.tableView.userInteractionEnabled = NO; }
    official = serverList(); selectedHall = 0;
    NativeConfig cfg;
    if (load_native_config([configPath fileSystemRepresentation], cfg) == ConfigStatus::ok) selectedHall = cfg.hall.room.index;
}
- (void)done { [self dismissViewControllerAnimated:YES completion:nil]; }
- (NSInteger)numberOfSectionsInTableView:(UITableView *)table { (void)table; return 5; }
- (NSInteger)tableView:(UITableView *)table numberOfRowsInSection:(NSInteger)section {
    (void)table; return section == 0 ? 1 : section == 1 ? official.servers.size() : section == 2 ? store.custom.size()+1 : section == 3 ? 24 : 1;
}
- (NSString *)tableView:(UITableView *)table titleForHeaderInSection:(NSInteger)section {
    (void)table; return @[@"LAN", @"Official internet servers", @"Custom profiles", @"Gathering Hall", @"Server list"][(NSUInteger)section];
}
- (NSString *)tableView:(UITableView *)table titleForFooterInSection:(NSInteger)section {
    (void)table;
    if (section == 0) return @"Changes apply to the next session after leaving the current hall. LAN uses the existing mhnet.json server, or add a custom LAN profile.";
    if (section == 3) return @"Select the same hall in PPSSPP. The native game’s requested custom hall number is validated separately; it is not assumed to be 24000.";
    if (section == 4) return @"HTTPS metadata → GitHub → validated cache → bundled fallback. Direct internet transport is not yet supported.";
    return nil;
}
- (UITableViewCell *)tableView:(UITableView *)table cellForRowAtIndexPath:(NSIndexPath *)index {
    (void)table;
    UITableViewCell *cell = [[[UITableViewCell alloc] initWithStyle:UITableViewCellStyleSubtitle reuseIdentifier:nil] autorelease];
    const ServerProfile *p = nullptr;
    if (index.section == 0) { cell.textLabel.text = @"Existing LAN configuration"; cell.accessoryType = (store.selected.empty() || store.selected == "lan") ? UITableViewCellAccessoryCheckmark : UITableViewCellAccessoryNone; }
    else if (index.section == 1) p = &official.servers[index.row];
    else if (index.section == 2) { if ((std::size_t)index.row < store.custom.size()) p = &store.custom[index.row]; else cell.textLabel.text = @"Add custom server…"; }
    else if (index.section == 3) { cell.textLabel.text = [NSString stringWithFormat:@"Gathering Hall %02ld", (long)index.row+1]; cell.accessoryType = selectedHall == index.row ? UITableViewCellAccessoryCheckmark : UITableViewCellAccessoryNone; }
    else cell.textLabel.text = refreshing ? @"Refreshing…" : @"Refresh official servers";
    if (p) {
        cell.textLabel.text = [NSString stringWithUTF8String:p->name.c_str()];
        cell.detailTextLabel.text = [NSString stringWithFormat:@"%s · %s · PRO %u · relay %u · offset %u%s", p->host.c_str(), server_transport_name(p->transport), p->pro_port, p->relay_port, p->port_offset, session_supported(*p) ? "" : " · unavailable"];
        cell.accessoryType = store.selected == p->id ? UITableViewCellAccessoryCheckmark : UITableViewCellAccessoryNone;
        if (!session_supported(*p)) cell.textLabel.textColor = [UIColor grayColor];
    }
    return cell;
}
- (BOOL)save {
    std::lock_guard<std::mutex> lock(settingsMutex);
    NSMutableDictionary *json = configuration();
    if (!json) { message(self, @"Existing mhnet.json must be valid. Other settings will not be replaced."); return NO; }
    unsigned nativeHall = observedHall.load();
    if (!nativeHall) {
        NativeConfig old;
        if (load_native_config([configPath fileSystemRepresentation], old) != ConfigStatus::ok) { message(self, @"Cannot read the existing native hall configuration."); return NO; }
        nativeHall = old.hall.hall;
    }
    char group[9]; std::snprintf(group, sizeof group, "MHP2Q%03u", selectedHall);
    json[@"halls"] = @{[NSString stringWithFormat:@"%u", nativeHall]: [NSString stringWithUTF8String:group]};
    NSData *bytes = [NSJSONSerialization dataWithJSONObject:json options:NSJSONWritingPrettyPrinted error:nil];
    NativeConfig candidate;
    if (!bytes || parse_native_config(std::string_view((const char *)bytes.bytes, bytes.length), candidate) != ConfigStatus::ok ||
        apply_server_selection(candidate, &store, &official, nullptr) != ConfigStatus::ok || !session_supported(candidate.profile)) {
        message(self, @"This selection is not supported. LAN requires a private IPv4 server; internet requires a supported TCP relay profile."); return NO;
    }
    NSString *storePath = [directory stringByAppendingPathComponent:@"servers.json"];
    NSData *previous = [NSData dataWithContentsOfFile:storePath];
    if (save_profile_store([storePath fileSystemRepresentation], store) != ConfigStatus::ok) { message(self, @"Could not save the profile store."); return NO; }
    if (![bytes writeToFile:configPath options:NSDataWritingAtomic error:nil]) {
        // Roll back the first file on ordinary write failure; never claim a complete save.
        if (previous) [previous writeToFile:storePath options:NSDataWritingAtomic error:nil];
        else [[NSFileManager defaultManager] removeItemAtPath:storePath error:nil];
        message(self, @"Could not save mhnet.json. Check configuration before entering another hall."); return NO;
    }
    [[NSUserDefaults standardUserDefaults] setBool:YES forKey:enabledKey];
    [self.tableView reloadData]; return YES;
}
- (void)tableView:(UITableView *)table didSelectRowAtIndexPath:(NSIndexPath *)index {
    [table deselectRowAtIndexPath:index animated:YES];
    if (index.section == 4) { [self refresh:0]; return; }
    if (index.section == 2 && (std::size_t)index.row == store.custom.size()) { [self addCustom]; return; }
    const auto previous = store; const unsigned oldHall = selectedHall;
    if (index.section == 0) store.selected = "lan";
    else if (index.section == 1) store.selected = official.servers[index.row].id;
    else if (index.section == 2) store.selected = store.custom[index.row].id;
    else selectedHall = (unsigned)index.row;
    if (![self save]) { store = previous; selectedHall = oldHall; }
}
- (void)addCustom {
    UIAlertController *a = [UIAlertController alertControllerWithTitle:@"Custom server" message:@"TCP relay: default PRO 27312, relay 27313, offset 10000. LAN: private IPv4, PRO 27312, offset 0." preferredStyle:UIAlertControllerStyleAlert];
    for (NSString *label in @[@"Name", @"Hostname or IPv4"]) [a addTextFieldWithConfigurationHandler:^(UITextField *f) { f.placeholder=label; f.autocapitalizationType=UITextAutocapitalizationTypeNone; f.autocorrectionType=UITextAutocorrectionTypeNo; }];
    [a addAction:[UIAlertAction actionWithTitle:@"Cancel" style:UIAlertActionStyleCancel handler:nil]];
    for (NSNumber *lan in @[@NO,@YES]) [a addAction:[UIAlertAction actionWithTitle:lan.boolValue ? @"Add LAN" : @"Add TCP relay" style:UIAlertActionStyleDefault handler:^(UIAlertAction *action) {
        (void)action;
        ServerProfile p; p.id = "custom:" + std::string([[[NSUUID UUID] UUIDString].lowercaseString substringToIndex:24].UTF8String);
        p.source=ProfileSource::custom; p.name=(a.textFields[0].text ?: @"").UTF8String; p.host=(a.textFields[1].text ?: @"").UTF8String;
        p.transport=lan.boolValue ? ServerTransport::lan : ServerTransport::relay; p.port_offset=lan.boolValue ? 0 : kDefaultInternetOffset;
        ProfileStore old=store; store.custom.push_back(p); store.selected=p.id;
        if (![self save]) store=old;
    }]];
    [self presentViewController:a animated:YES completion:nil];
}
- (BOOL)tableView:(UITableView *)table canEditRowAtIndexPath:(NSIndexPath *)index { (void)table; return index.section == 2 && (std::size_t)index.row < store.custom.size(); }
- (void)tableView:(UITableView *)table commitEditingStyle:(UITableViewCellEditingStyle)style forRowAtIndexPath:(NSIndexPath *)index {
    (void)table; if (style != UITableViewCellEditingStyleDelete) return;
    ProfileStore old=store; const auto id=store.custom[index.row].id;
    if (store.selected == id) { message(self, @"Select another profile before deleting this one."); return; }
    store.custom.erase(store.custom.begin()+index.row); if (![self save]) store=old;
}
- (void)refresh:(NSUInteger)source {
    if (canPresent && !canPresent()) { refreshing=NO; message(self, @"Leave the current session before refreshing settings."); return; }
    if (refreshing && source == 0) return;
    if (source >= 2) { refreshing=NO; official=serverList(); [self.tableView reloadData]; message(self, @"Refresh unavailable. Retained the validated cache or bundled list."); return; }
    refreshing=YES; [self.tableView reloadData];
    NSArray *urls=@[@"https://metadata.ppsspp.org/adhoc-servers.json", @"https://raw.githubusercontent.com/hrydgard/ppsspp/master/assets/adhoc-servers.json"];
    NSMutableURLRequest *request=[NSMutableURLRequest requestWithURL:[NSURL URLWithString:urls[source]]]; request.timeoutInterval=15;
    // Download to a temporary file: inspect its size before reading into memory.
    NSURLSessionDownloadTask *task=[[NSURLSession sharedSession] downloadTaskWithRequest:request completionHandler:^(NSURL *url, NSURLResponse *response, NSError *error) {
        NSDictionary *attrs=url ? [[NSFileManager defaultManager] attributesOfItemAtPath:url.path error:nil] : nil;
        NSData *data=nil; OfficialServerList parsed;
        if (!error && [(NSHTTPURLResponse *)response statusCode] == 200 && [response.URL.scheme isEqualToString:@"https"] && attrs && [attrs fileSize] <= kMaxServerListBytes)
            data=[NSData dataWithContentsOfURL:url];
        const BOOL valid=data && parse_ppsspp_server_list(std::string_view((const char *)data.bytes,data.length),parsed)==ConfigStatus::ok;
        const BOOL saved=valid && [data writeToFile:[directory stringByAppendingPathComponent:@"official-servers.json"] options:NSDataWritingAtomic error:nil];
        dispatch_async(dispatch_get_main_queue(), ^{ if (saved) { refreshing=NO; official=serverList(); [self.tableView reloadData]; } else [self refresh:source+1]; });
    }]; [task resume];
}
@end
@interface MHNetSettingsLauncher : NSObject <UIGestureRecognizerDelegate>
- (void)windowReady:(NSNotification *)note;
- (void)open:(UILongPressGestureRecognizer *)gesture;
@end
@implementation MHNetSettingsLauncher
- (BOOL)gestureRecognizer:(UIGestureRecognizer *)first shouldRecognizeSimultaneouslyWithGestureRecognizer:(UIGestureRecognizer *)second {
    (void)first; (void)second; return YES;
}
- (void)windowReady:(NSNotification *)note {
    UIWindow *window=note.object;
    if (![window isKindOfClass:[UIWindow class]] || window.windowLevel != UIWindowLevelNormal) return;
    for (UIGestureRecognizer *g in window.gestureRecognizers) if ([g.name isEqualToString:@"MHNet settings"]) return;
    UILongPressGestureRecognizer *g=[[[UILongPressGestureRecognizer alloc] initWithTarget:self action:@selector(open:)] autorelease];
    g.delegate=self; g.delaysTouchesBegan=NO; g.delaysTouchesEnded=NO;
    g.name=@"MHNet settings"; g.numberOfTouchesRequired=3; g.minimumPressDuration=1.2; g.cancelsTouchesInView=NO;
    [window addGestureRecognizer:g];
}
- (void)open:(UILongPressGestureRecognizer *)gesture {
    if (gesture.state != UIGestureRecognizerStateBegan) return;
    UIViewController *root=((UIWindow *)gesture.view).rootViewController;
    while (root.presentedViewController) root=root.presentedViewController;
    if (root && canPresent && !canPresent()) { message(root, @"Leave the current hall and wait for disconnection before opening MHNet settings."); return; }
    if ([root isKindOfClass:[UINavigationController class]] && [((UINavigationController *)root).topViewController isKindOfClass:[MHNetSettings class]]) return;
    if (!root || [root isKindOfClass:[MHNetSettings class]] || [root.navigationController.topViewController isKindOfClass:[MHNetSettings class]]) return;
    MHNetSettings *settings=[[[MHNetSettings alloc] initWithStyle:UITableViewStyleGrouped] autorelease];
    UINavigationController *nav=[[[UINavigationController alloc] initWithRootViewController:settings] autorelease];
    nav.modalPresentationStyle=UIModalPresentationFormSheet; [root presentViewController:nav animated:YES completion:nil];
}
@end
void mhnet_settings_install(const std::string& path, const std::string& bundled, bool (*can_present)()) {
    canPresent=can_present;
    configPath=[[NSString stringWithUTF8String:path.c_str()] copy]; directory=[[configPath stringByDeletingLastPathComponent] copy];
    bundlePath=[[NSString stringWithUTF8String:bundled.c_str()] copy];
    dispatch_async(dispatch_get_main_queue(), ^{
        static MHNetSettingsLauncher *launcher=[[MHNetSettingsLauncher alloc] init];
        [[NSNotificationCenter defaultCenter] addObserver:launcher selector:@selector(windowReady:) name:UIWindowDidBecomeKeyNotification object:nil];
        for (UIWindow *window in [UIApplication sharedApplication].windows) [launcher windowReady:[NSNotification notificationWithName:UIWindowDidBecomeKeyNotification object:window]];
    });
}
void mhnet_settings_observe_hall(unsigned hall) {
    RoomSelection ignored;
    if (native_custom_descriptor(hall,ignored)) observedHall.store(hall);
}
bool mhnet_settings_next(NativeConfig& config, unsigned actual_hall) {
    std::lock_guard<std::mutex> lock(settingsMutex);
    if (![[NSUserDefaults standardUserDefaults] boolForKey:enabledKey]) return false;
    if (!actual_hall) actual_hall = observedHall.load();
    RoomSelection ignored; if (!native_custom_descriptor(actual_hall,ignored)) return false;
    NativeConfig loaded; if (load_native_config([configPath fileSystemRepresentation], loaded) != ConfigStatus::ok) return false;
    ProfileStore profiles; if (load_profile_store([[directory stringByAppendingPathComponent:@"servers.json"] fileSystemRepresentation],profiles) != ConfigStatus::ok) return false;
    OfficialServerList official=serverList();
    if (apply_server_selection(loaded,&profiles,&official,nullptr) != ConfigStatus::ok || !session_supported(loaded.profile)) return false;
    // Carry only settings owned by this panel. Identity, diagnostics and gameplay gates stay pinned.
    config.profile=loaded.profile; config.lan=loaded.lan; config.hall=loaded.hall; config.hall.hall=actual_hall;
    return true;
}
