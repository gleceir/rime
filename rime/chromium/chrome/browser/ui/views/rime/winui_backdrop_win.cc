// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/views/rime/winui_backdrop_win.h"

#include <windows.h>

#include <appmodel.h>
#include <dispatcherqueue.h>
#include <dwmapi.h>
#include <inspectable.h>
#include <roapi.h>
#include <windows.foundation.h>
#include <windows.ui.composition.desktop.h>
#include <windows.ui.composition.h>
#include <windows.ui.composition.interop.h>
#include <winstring.h>
#include <wrl/client.h>
#include <wrl/implements.h>

#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "base/check.h"
#include "base/files/file_path.h"
#include "base/logging.h"
#include "base/no_destructor.h"
#include "base/win/iat_patch_function.h"
#include "base/win/scoped_hstring.h"

namespace rime {
namespace {

using Microsoft::WRL::ComPtr;
namespace WUC = ABI::Windows::UI::Composition;

// Microsoft.UI.Composition.SystemBackdrops and friends, from the Windows App
// SDK metadata (Microsoft.UI.winmd). Only the methods Rime calls are named;
// the order matches the metadata so the vtables line up.

MIDL_INTERFACE("397DAFE4-B6C2-5BB9-951D-F5707DE8B7BC")
ICompositionSupportsSystemBackdrop : public IInspectable {
  virtual HRESULT STDMETHODCALLTYPE get_SystemBackdrop(
      WUC::ICompositionBrush** value) = 0;
  virtual HRESULT STDMETHODCALLTYPE put_SystemBackdrop(
      WUC::ICompositionBrush* value) = 0;
};

MIDL_INTERFACE("7C20A6AF-8EB3-5F08-BDFC-6D35E35DFE45")
IDesktopAcrylicController : public IInspectable {
  virtual HRESULT STDMETHODCALLTYPE get_FallbackColor(
      ABI::Windows::UI::Color* value) = 0;
  virtual HRESULT STDMETHODCALLTYPE put_FallbackColor(
      ABI::Windows::UI::Color value) = 0;
  virtual HRESULT STDMETHODCALLTYPE get_LuminosityOpacity(float* value) = 0;
  virtual HRESULT STDMETHODCALLTYPE put_LuminosityOpacity(float value) = 0;
  virtual HRESULT STDMETHODCALLTYPE get_TintColor(
      ABI::Windows::UI::Color* value) = 0;
  virtual HRESULT STDMETHODCALLTYPE put_TintColor(
      ABI::Windows::UI::Color value) = 0;
};

MIDL_INTERFACE("EBCCE1B9-0E0C-5431-AB0E-00F3F0669962")
ISystemBackdropConfiguration : public IInspectable {
  virtual HRESULT STDMETHODCALLTYPE get_HighContrastBackgroundColor(
      IInspectable** value) = 0;
  virtual HRESULT STDMETHODCALLTYPE put_HighContrastBackgroundColor(
      IInspectable* value) = 0;
  virtual HRESULT STDMETHODCALLTYPE get_IsHighContrast(boolean* value) = 0;
  virtual HRESULT STDMETHODCALLTYPE put_IsHighContrast(boolean value) = 0;
  virtual HRESULT STDMETHODCALLTYPE get_IsInputActive(boolean* value) = 0;
  virtual HRESULT STDMETHODCALLTYPE put_IsInputActive(boolean value) = 0;
  virtual HRESULT STDMETHODCALLTYPE get_Theme(int* value) = 0;
  virtual HRESULT STDMETHODCALLTYPE put_Theme(int value) = 0;
};

MIDL_INTERFACE("9C56FE7C-98EB-5F89-AD97-DAD57FC30C8C")
ISystemBackdropControllerWithTargets : public IInspectable {
  virtual HRESULT STDMETHODCALLTYPE get_State(int* value) = 0;
  virtual HRESULT STDMETHODCALLTYPE AddSystemBackdropTarget(
      ICompositionSupportsSystemBackdrop* target, boolean* result) = 0;
  virtual HRESULT STDMETHODCALLTYPE RemoveAllSystemBackdropTargets() = 0;
  virtual HRESULT STDMETHODCALLTYPE RemoveSystemBackdropTarget(
      ICompositionSupportsSystemBackdrop* target, boolean* result) = 0;
  virtual HRESULT STDMETHODCALLTYPE SetSystemBackdropConfiguration(
      ISystemBackdropConfiguration* configuration) = 0;
};

MIDL_INTERFACE("F18D6145-722B-593D-BCF2-A61E713F0037")
IDispatcherQueueControllerStatics : public IInspectable {
  virtual HRESULT STDMETHODCALLTYPE CreateOnDedicatedThread(
      IInspectable** result) = 0;
  virtual HRESULT STDMETHODCALLTYPE CreateOnCurrentThread(
      IInspectable** result) = 0;
};

// SystemBackdropTheme.
constexpr int kThemeLight = 1;
constexpr int kThemeDark = 2;

// Aside's acrylic tint and fallback (--color-aside-windows10-acrylic-tint and
// -fallback).
constexpr ABI::Windows::UI::Color kDarkTint = {0xFF, 0x17, 0x17, 0x17};
constexpr ABI::Windows::UI::Color kLightTint = {0xFF, 0xFF, 0xFF, 0xFF};

// Windows App SDK framework packages with DesktopAcrylicController targets,
// newest first.
constexpr const wchar_t* kRuntimeFamilies[] = {
    L"Microsoft.WindowsAppRuntime.2_8wekyb3d8bbwe",
    L"Microsoft.WindowsAppRuntime.1.8_8wekyb3d8bbwe",
    L"Microsoft.WindowsAppRuntime.1.7_8wekyb3d8bbwe",
    L"Microsoft.WindowsAppRuntime.1.6_8wekyb3d8bbwe",
};

// The runtime's DLLs that the backdrop controller uses, in load order so each
// one's imports are already loaded.
constexpr const wchar_t* kRuntimeDlls[] = {
    L"Microsoft.UI.Composition.OSSupport.dll",
    L"marshal.dll",
    L"Microsoft.Internal.FrameworkUdk.dll",
    L"CoreMessagingXP.dll",
    L"Microsoft.UI.Input.dll",
    L"Microsoft.InputStateManager.dll",
    L"dwmcorei.dll",
    L"dcompi.dll",
    L"wuceffectsi.dll",
};

using DllGetActivationFactoryFn = HRESULT(WINAPI*)(HSTRING,
                                                   IActivationFactory**);

struct Runtime {
  base::FilePath dir;
  std::vector<std::unique_ptr<base::win::IATPatchFunction>> patches;
  ComPtr<IInspectable> lifted_dispatcher_queue_controller;
  ComPtr<ABI::Windows::System::IDispatcherQueueController>
      dispatcher_queue_controller;
};

Runtime* g_runtime = nullptr;

// The DLL of the runtime that holds a Windows App SDK class.
const wchar_t* GetDllForClass(std::wstring_view name) {
  struct Prefix {
    std::wstring_view prefix;
    const wchar_t* dll;
  };
  static constexpr Prefix kPrefixes[] = {
      {L"Microsoft.UI.Composition.SystemBackdrops.", L"wuceffectsi.dll"},
      {L"Microsoft.UI.Composition.", L"dcompi.dll"},
      {L"Microsoft.UI.Dispatching.", L"CoreMessagingXP.dll"},
      {L"Microsoft.UI.Content.", L"Microsoft.UI.Input.dll"},
      {L"Microsoft.UI.Input.", L"Microsoft.UI.Input.dll"},
      {L"Microsoft.UI.Windowing.", L"Microsoft.UI.Windowing.dll"},
  };
  for (const Prefix& prefix : kPrefixes) {
    if (name.starts_with(prefix.prefix)) {
      return prefix.dll;
    }
  }
  return nullptr;
}

HRESULT GetRuntimeFactory(HSTRING class_id, IActivationFactory** factory) {
  const wchar_t* dll = GetDllForClass(
      WindowsGetStringRawBuffer(class_id, nullptr));
  if (!dll || !g_runtime) {
    return REGDB_E_CLASSNOTREG;
  }
  HMODULE module = LoadLibraryExW(
      g_runtime->dir.Append(dll).value().c_str(), nullptr,
      LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
  if (!module) {
    return HRESULT_FROM_WIN32(GetLastError());
  }
  auto get_factory = reinterpret_cast<DllGetActivationFactoryFn>(
      GetProcAddress(module, "DllGetActivationFactory"));
  return get_factory ? get_factory(class_id, factory) : E_NOINTERFACE;
}

HRESULT ActivateRuntimeClass(const wchar_t* name, IInspectable** instance) {
  ComPtr<IActivationFactory> factory;
  HRESULT hr = GetRuntimeFactory(
      base::win::ScopedHString::Create(name).get(), &factory);
  return SUCCEEDED(hr) ? factory->ActivateInstance(instance) : hr;
}

// Unpackaged apps have no registration for the runtime's classes, so the
// runtime's own lookups of them go through here, the way Windows App SDK's
// reg-free activation does for apps that ship it.
HRESULT WINAPI RoGetActivationFactoryHook(HSTRING class_id,
                                          REFIID iid,
                                          void** factory) {
  ComPtr<IActivationFactory> runtime_factory;
  if (SUCCEEDED(GetRuntimeFactory(class_id, &runtime_factory))) {
    return runtime_factory.CopyTo(iid, factory);
  }
  return ::RoGetActivationFactory(class_id, iid, factory);
}

std::optional<base::FilePath> FindRuntime() {
  for (const wchar_t* family : kRuntimeFamilies) {
    UINT32 count = 0;
    UINT32 buffer_length = 0;
    if (GetPackagesByPackageFamily(family, &count, nullptr, &buffer_length,
                                   nullptr) != ERROR_INSUFFICIENT_BUFFER ||
        count == 0) {
      continue;
    }
    std::vector<PWSTR> names(count);
    std::vector<WCHAR> buffer(buffer_length);
    if (GetPackagesByPackageFamily(family, &count, names.data(),
                                   &buffer_length, buffer.data()) !=
        ERROR_SUCCESS) {
      continue;
    }

    // Takes the newest x64 version.
    const wchar_t* best = nullptr;
    UINT64 best_version = 0;
    for (UINT32 i = 0; i < count; ++i) {
      BYTE id_buffer[1024];
      UINT32 id_length = sizeof(id_buffer);
      if (PackageIdFromFullName(names[i], PACKAGE_INFORMATION_BASIC,
                                &id_length, id_buffer) != ERROR_SUCCESS) {
        continue;
      }
      const auto* id = reinterpret_cast<const PACKAGE_ID*>(id_buffer);
      if (id->processorArchitecture != PROCESSOR_ARCHITECTURE_AMD64) {
        continue;
      }
      if (!best || id->version.Version > best_version) {
        best = names[i];
        best_version = id->version.Version;
      }
    }
    if (!best) {
      continue;
    }

    UINT32 path_length = 0;
    GetPackagePathByFullName(best, &path_length, nullptr);
    std::wstring path(path_length, L'\0');
    if (path_length == 0 ||
        GetPackagePathByFullName(best, &path_length, path.data()) !=
            ERROR_SUCCESS) {
      continue;
    }
    path.resize(wcslen(path.c_str()));
    return base::FilePath(path);
  }
  return std::nullopt;
}

// Loads the runtime once per process, on the UI thread.
bool EnsureRuntime() {
  static bool tried = false;
  if (tried) {
    return g_runtime;
  }
  tried = true;

  std::optional<base::FilePath> dir = FindRuntime();
  if (!dir) {
    LOG(WARNING) << "Windows App SDK runtime not found; using the DWM backdrop";
    return false;
  }

  auto runtime = std::make_unique<Runtime>();
  runtime->dir = *dir;
  for (const wchar_t* dll : kRuntimeDlls) {
    HMODULE module = LoadLibraryExW(
        dir->Append(dll).value().c_str(), nullptr,
        LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
    if (!module) {
      LOG(ERROR) << "Failed to load " << dll << ": " << GetLastError();
      return false;
    }
    auto patch = std::make_unique<base::win::IATPatchFunction>();
    if (patch->PatchFromModule(module, "api-ms-win-core-winrt-l1-1-0.dll",
                               "RoGetActivationFactory",
                               reinterpret_cast<void*>(
                                   &RoGetActivationFactoryHook)) ==
        NO_ERROR) {
      runtime->patches.push_back(std::move(patch));
    }
  }
  g_runtime = runtime.release();

  // The controller needs a Windows App SDK dispatcher queue and a system one
  // on the thread, as WinUI apps have.
  ComPtr<IActivationFactory> factory;
  ComPtr<IDispatcherQueueControllerStatics> statics;
  HRESULT hr = GetRuntimeFactory(
      base::win::ScopedHString::Create(
          L"Microsoft.UI.Dispatching.DispatcherQueueController")
          .get(),
      &factory);
  if (SUCCEEDED(hr)) {
    hr = factory.As(&statics);
  }
  if (SUCCEEDED(hr)) {
    hr = statics->CreateOnCurrentThread(
        &g_runtime->lifted_dispatcher_queue_controller);
  }
  if (FAILED(hr)) {
    LOG(ERROR) << "Failed to create the WinUI dispatcher queue: " << hr;
    return false;
  }

  HMODULE core_messaging = LoadLibraryExW(L"CoreMessaging.dll", nullptr,
                                          LOAD_LIBRARY_SEARCH_SYSTEM32);
  auto create_queue =
      core_messaging
          ? reinterpret_cast<decltype(&CreateDispatcherQueueController)>(
                GetProcAddress(core_messaging,
                               "CreateDispatcherQueueController"))
          : nullptr;
  if (create_queue) {
    DispatcherQueueOptions options = {sizeof(options), DQTYPE_THREAD_CURRENT,
                                      DQTAT_COM_STA};
    // Fails harmlessly when the thread already has one.
    create_queue(options, &g_runtime->dispatcher_queue_controller);
  }
  return true;
}

class WinUIBackdropImpl;

// What the controller draws into: it hands over its acrylic brush, which
// fills a visual behind everything else in the window.
class BackdropTarget
    : public Microsoft::WRL::RuntimeClass<
          Microsoft::WRL::RuntimeClassFlags<Microsoft::WRL::WinRt>,
          ICompositionSupportsSystemBackdrop> {
  InspectableClass(L"Rime.WindowBackdropTarget", BaseTrust)

 public:
  explicit BackdropTarget(HWND hwnd) : hwnd_(hwnd) {}

  void Detach() {
    if (sprite_) {
      sprite_->put_Brush(nullptr);
    }
    if (target_) {
      ComPtr<WUC::ICompositionTarget> target;
      if (SUCCEEDED(target_.As(&target))) {
        target->put_Root(nullptr);
      }
    }
    sprite_.Reset();
    target_.Reset();
    brush_.Reset();
    hwnd_ = nullptr;
  }

  // ICompositionSupportsSystemBackdrop:
  IFACEMETHODIMP get_SystemBackdrop(WUC::ICompositionBrush** value) override {
    return brush_.CopyTo(value);
  }

  IFACEMETHODIMP put_SystemBackdrop(WUC::ICompositionBrush* value) override {
    brush_ = value;
    if (!hwnd_) {
      return S_OK;
    }
    if (!value) {
      return sprite_ ? sprite_->put_Brush(nullptr) : S_OK;
    }
    if (!sprite_) {
      HRESULT hr = CreateVisual(value);
      if (FAILED(hr)) {
        LOG(ERROR) << "Failed to place the window backdrop: " << hr;
        return hr;
      }
    }
    return sprite_->put_Brush(value);
  }

 private:
  // A visual below the window's content, the size of the window.
  HRESULT CreateVisual(WUC::ICompositionBrush* brush) {
    ComPtr<WUC::ICompositionObject> object;
    HRESULT hr = brush->QueryInterface(IID_PPV_ARGS(&object));
    ComPtr<WUC::ICompositor> compositor;
    if (SUCCEEDED(hr)) {
      hr = object->get_Compositor(&compositor);
    }
    ComPtr<WUC::Desktop::ICompositorDesktopInterop> interop;
    if (SUCCEEDED(hr)) {
      hr = compositor.As(&interop);
    }
    if (SUCCEEDED(hr)) {
      hr = interop->CreateDesktopWindowTarget(hwnd_, /*isTopmost=*/FALSE,
                                              &target_);
    }
    ComPtr<WUC::ISpriteVisual> sprite;
    if (SUCCEEDED(hr)) {
      hr = compositor->CreateSpriteVisual(&sprite);
    }
    ComPtr<WUC::IVisual> visual;
    ComPtr<WUC::IVisual2> visual2;
    if (SUCCEEDED(hr)) {
      hr = sprite.As(&visual);
    }
    if (SUCCEEDED(hr)) {
      hr = sprite.As(&visual2);
    }
    if (SUCCEEDED(hr)) {
      hr = visual2->put_RelativeSizeAdjustment({1.0f, 1.0f});
    }
    ComPtr<WUC::ICompositionTarget> target;
    if (SUCCEEDED(hr)) {
      hr = target_.As(&target);
    }
    if (SUCCEEDED(hr)) {
      hr = target->put_Root(visual.Get());
    }
    if (SUCCEEDED(hr)) {
      sprite_ = std::move(sprite);
    } else {
      target_.Reset();
    }
    return hr;
  }

  HWND hwnd_;
  ComPtr<WUC::ICompositionBrush> brush_;
  ComPtr<WUC::Desktop::IDesktopWindowTarget> target_;
  ComPtr<WUC::ISpriteVisual> sprite_;
};

class WinUIBackdropImpl : public WinUIBackdrop {
 public:
  explicit WinUIBackdropImpl(HWND hwnd) : hwnd_(hwnd) {}

  ~WinUIBackdropImpl() override {
    if (controller_targets_) {
      controller_targets_->RemoveAllSystemBackdropTargets();
    }
    if (target_) {
      target_->Detach();
    }
    if (controller_) {
      ComPtr<ABI::Windows::Foundation::IClosable> closable;
      if (SUCCEEDED(controller_.As(&closable))) {
        closable->Close();
      }
    }
    if (IsWindow(hwnd_)) {
      BOOL use_host_backdrop = FALSE;
      DwmSetWindowAttribute(hwnd_, DWMWA_USE_HOSTBACKDROPBRUSH,
                            &use_host_backdrop, sizeof(use_host_backdrop));
    }
  }

  HRESULT Init(bool dark) {
    // The acrylic samples what is behind the window.
    BOOL use_host_backdrop = TRUE;
    HRESULT hr = DwmSetWindowAttribute(hwnd_, DWMWA_USE_HOSTBACKDROPBRUSH,
                                       &use_host_backdrop,
                                       sizeof(use_host_backdrop));
    if (FAILED(hr)) {
      return hr;
    }

    ComPtr<IInspectable> controller;
    hr = ActivateRuntimeClass(
        L"Microsoft.UI.Composition.SystemBackdrops.DesktopAcrylicController",
        &controller);
    ComPtr<IInspectable> configuration;
    if (SUCCEEDED(hr)) {
      hr = ActivateRuntimeClass(
          L"Microsoft.UI.Composition.SystemBackdrops."
          L"SystemBackdropConfiguration",
          &configuration);
    }
    if (SUCCEEDED(hr)) {
      hr = controller.As(&controller_);
    }
    if (SUCCEEDED(hr)) {
      hr = controller.As(&controller_targets_);
    }
    if (SUCCEEDED(hr)) {
      hr = configuration.As(&configuration_);
    }
    if (FAILED(hr)) {
      return hr;
    }

    // Set up in the order Aside does: the configuration, then the colors,
    // then the target. Aside keeps the material active when the window is
    // inactive, rather than switching to the flat fallback color.
    configuration_->put_IsInputActive(true);
    ApplyTheme(dark);
    target_ = Microsoft::WRL::Make<BackdropTarget>(hwnd_);
    boolean added = false;
    hr = controller_targets_->AddSystemBackdropTarget(target_.Get(), &added);
    if (SUCCEEDED(hr) && !added) {
      hr = E_FAIL;
    }
    return hr;
  }

  // WinUIBackdrop:
  bool IsDark() const override { return dark_; }

 private:
  void ApplyTheme(bool dark) {
    dark_ = dark;
    // Aside's configuration theme is the opposite of its UI theme, which
    // gives the dark UI the lighter, more see-through acrylic. Rime matches
    // it as measured.
    configuration_->put_Theme(dark ? kThemeLight : kThemeDark);
    controller_targets_->SetSystemBackdropConfiguration(configuration_.Get());
    const ABI::Windows::UI::Color tint = dark ? kDarkTint : kLightTint;
    controller_->put_TintColor(tint);
    controller_->put_FallbackColor(tint);
  }

  const HWND hwnd_;
  bool dark_ = true;
  ComPtr<IDesktopAcrylicController> controller_;
  ComPtr<ISystemBackdropControllerWithTargets> controller_targets_;
  ComPtr<ISystemBackdropConfiguration> configuration_;
  ComPtr<BackdropTarget> target_;
};

}  // namespace

// static
std::unique_ptr<WinUIBackdrop> WinUIBackdrop::Create(HWND hwnd, bool dark) {
  if (!hwnd || !EnsureRuntime()) {
    return nullptr;
  }
  auto backdrop = std::make_unique<WinUIBackdropImpl>(hwnd);
  HRESULT hr = backdrop->Init(dark);
  if (FAILED(hr)) {
    LOG(ERROR) << "Failed to create the WinUI window backdrop: " << hr;
    return nullptr;
  }
  return backdrop;
}

}  // namespace rime
