// User-local mapping of semantic actions to the verified installed
// IcoMoon SF-Symbols Regular v1.0 font. No font binary or path data included.
// This is a non-Apple distribution: github.com/DrunkSonic/SF-Symbols-for-Windows.
// Only activated for a byte-identical installed font; no other version is assumed.
static UINT32 localCodepoint(Icon icon) {
    switch(icon){
    case Icon::back: return 0xeba4;
    case Icon::forward: return 0xeba8;
    case Icon::reload: return 0xeb34;
    case Icon::close: return 0xebe5;
    case Icon::search: return 0xf12c;
    case Icon::add: return 0xec22;
    case Icon::minus: return 0xec17;
    case Icon::panel: return 0xed7c;
    case Icon::more: return 0xef5e;
    case Icon::star: return 0xf038;
    case Icon::marked: return 0xf032;
    case Icon::globe: return 0xf1cf;
    case Icon::history: return 0xed2a;
    case Icon::file: return 0xf297;
    case Icon::download: return 0xf2c4;
    case Icon::gear: return 0xef6b;
    case Icon::theme: return 0xf106;
    case Icon::glass: return 0xecf5;
    case Icon::opaque: return 0xf0ad;
    case Icon::palette: return 0xf174;
    case Icon::folder: return 0xf2d9;
    case Icon::tabs: return 0xf0d4;
    case Icon::arrow: return 0xebcc;
    case Icon::lock: return 0xeedc;
    case Icon::warn: return 0xec10;
    case Icon::privateMode: return 0xedc5;
    case Icon::secure: return 0xeedc;
    case Icon::check: return 0xebce;
    case Icon::up: return 0xebcd;
    case Icon::down: return 0xebb1;
    case Icon::print: return 0xef03;
    case Icon::full: return 0xedc0;
    case Icon::clear: return 0xf2f6;
    case Icon::cancel: return 0xea5a;
    case Icon::mute: return 0xf13a;
    case Icon::audio: return 0xf141;
    case Icon::pause: return 0xf179;
    case Icon::play: return 0xf17d;
    case Icon::restore: return 0xeb37;
    case Icon::link: return 0xf24c;
    case Icon::moveLeft: return 0xeb3d;
    case Icon::moveRight: return 0xeb3f;
    case Icon::expand: return 0xeb53;
    case Icon::permission: return 0xebbe;
    case Icon::copy: return 0xecc7;
    case Icon::pin: return 0xeebd;
    case Icon::pageMenu: return 0xec5c;
    case Icon::microphone: return 0xf113;
    case Icon::hand: return 0xedcf;
    case Icon::phone: return 0xee83;
    case Icon::group: return 0xeb9c;
    case Icon::newTab: return 0xf0c9;
    case Icon::privateTab: return 0xeece;
    case Icon::dismiss: return 0xec0a;
    case Icon::person: return 0xf258;
    case Icon::key: return 0xeeb1;
    case Icon::contrast: return 0xf106;
    case Icon::picture: return 0xeda6;
    case Icon::send: return 0xeba0;
    case Icon::stop: return 0xf16f;
    case Icon::eye: return 0xeddf;
    case Icon::eyeSlash: return 0xedde;
    case Icon::compose: return 0xf2f0;
    case Icon::chevronBack: return 0xebc6;
    case Icon::bolt: return 0xf009;
    case Icon::multitask: return 0xf14e;
    default: return 0;
    }
}
