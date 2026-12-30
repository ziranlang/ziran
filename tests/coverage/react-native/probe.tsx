import { pictureCases } from "./pictures.ts";
import { pictureHost } from "./picture-host.ts";
import { transferCases } from "./transfer.ts";
import { transferHost } from "./transfer-host.ts";
import { panCases } from "./pan.ts";
import { panHost } from "./pan-host.ts";
import { cascade } from "./style-cascade.ts";
import { cascadeHost } from "./cascade-host.ts";
import { presses } from "./presses.ts";
import { pressHost } from "./press-host.ts";
import { listCases } from "./lists.ts";
import { dialogHost, listHost, shapeHost } from "./lists-host.ts";
import { controlCases } from "./controls.ts";
import { controlHost } from "./controls-host.ts";
import { modalCases } from "./modal.ts";
import { replacedCases } from "./replaced.ts";
import { plainCases } from "./plain-props.ts";
import { measureCases } from "./measures.ts";
import { lookCases } from "./looks.ts";
import { methodCases, scrollers } from "./methods.ts";
import { shapeCases } from "./shapes.ts";
import { feedbackCases } from "./feedback.ts";
import { movingCases } from "./moving.ts";
import { noticeCases } from "./notices.ts";
import { logCases, logHost } from "./logs.ts";
import { appearCases } from "./appear.ts";
import { appearHost } from "./appear-host.ts";
import { surroundCases } from "./surround.ts";
import { askOf, phoneCases } from "./phone.ts";
import { structureCases } from "./structure.ts";
import { tapCases } from "./taps.ts";
import { tapHost } from "./taps-host.ts";
import { drawnHost, launchHost } from "./surround-host.ts";
import { noticeHost } from "./notice-host.ts";
import { moveHost } from "./moving-host.ts";
import { holdHost } from "./feedback-host.ts";
import { lookHost } from "./looks-host.ts";
import { measureHost } from "./measures-host.ts";
import { retention } from "./retention.ts";
import { retentionHost } from "./retention-host.ts";
import { interaction } from "./interaction.ts";
import { interactionHost } from "./interaction-host.ts";
import { editing } from "./editing.ts";
import { editingHost } from "./editing-host.ts";
import { navigation } from "./navigation.ts";
import { navigationHost } from "./navigation-host.ts";
import { accessibility } from "./accessibility.ts";
import { readerHost } from "./reader-host.ts";
import { keyboard, keyboardView } from "./keyboard.ts";
import { env } from "ziran/process/command";
import { pictures, requestTree } from "./image-requests.ts";
import { events } from "./events.ts";
import { targetHost } from "./target-host.ts";
import { targetCases } from "./targets.ts";
import { eventHost } from "./event-host.ts";
import {
  component,
  createElement,
  createRoot,
  useEffect,
  useRef,
  useContext,
  useState
} from "ziran/react";
import {
  AccessibilityInfo,
  ActivityIndicator,
  ProgressBarAndroid,
  ImageBackground,
  KeyboardAvoidingView,
  DrawerLayoutAndroid,
  RefreshControl,
  ScrollView,
  Switch,
  ActionSheetIOS,
  Alert,
  Animated,
  AppRegistry,
  AppState,
  Appearance,
  AssetRegistry,
  BackHandler,
  Button,
  Clipboard,
  DevMenu,
  DevSettings,
  Networking,
  codegenNativeCommands,
  codegenNativeComponent,
  requireNativeComponent,
  PlatformColor,
  unstable_VirtualView,
  unstable_getScrollParent,
  DeviceEventEmitter,
  DeviceInfo,
  Dimensions,
  DynamicColorIOS,
  Easing,
  EventEmitter,
  I18nManager,
  Image,
  Keyboard,
  LayoutAnimation,
  Linking,
  FlatList,
  ErrorUtils,
  LogBox,
  Modal,
  SectionList,
  VirtualizedList,
  NativeAppEventEmitter,
  NativeComponentRegistry,
  NativeEventEmitter,
  NativeModules,
  PanResponder,
  PermissionsAndroid,
  PixelRatio,
  Platform,
  Pressable,
  PushNotificationIOS,
  ReactNativeVersion,
  SafeAreaView,
  Settings,
  Share,
  StatusBar,
  StyleSheet,
  Systrace,
  Text,
  TextInput,
  ToastAndroid,
  TouchableHighlight,
  TouchableNativeFeedback,
  TouchableOpacity,
  TouchableWithoutFeedback,
  TurboModuleRegistry,
  UIManager,
  UTFSequence,
  Vibration,
  View,
  VirtualViewMode,
  renderApplication,
  findNodeHandle,
  processColor,
  registerCallableModule,
  unstable_DEFAULT_INITIAL_NUM_TO_RENDER,
  unstable_NativeText,
  unstable_VirtualArray,
  unstable_VirtualColumnGenerator,
  unstable_createVirtualCollectionView,
  unstable_VirtualRow,
  unstable_VirtualColumn,
  experimental_LayoutConformance,
  RootTagContext,
  unstable_NativeView,
  unstable_TextAncestorContext,
  VirtualizedSectionList,
  useAnimatedColor,
  useAnimatedValue,
  useAnimatedValueXY,
  useColorScheme,
  usePressability,
  useWindowDimensions
} from "ziran/react/native";
import { measure, wait } from "./case.ts";
import { animated } from "./animated.ts";
import { Boxes, measured } from "./boxes.tsx";
import { components, elements, tree } from "./elements.ts";
import { hooks, useHooks } from "./hooks.ts";
import { layout } from "./layout.ts";
import { notifications } from "./notifications.ts";
import { platform } from "./platform.ts";
import { services } from "./services.ts";
import { values } from "./values.ts";

const native: any = {
  AccessibilityInfo,
  ActivityIndicator,
  ProgressBarAndroid,
  ImageBackground,
  KeyboardAvoidingView,
  DrawerLayoutAndroid,
  RefreshControl,
  ScrollView,
  Switch,
  ActionSheetIOS,
  Alert,
  Animated,
  AppRegistry,
  AppState,
  Appearance,
  AssetRegistry,
  BackHandler,
  Button,
  Clipboard,
  DevMenu,
  DevSettings,
  Networking,
  codegenNativeCommands,
  codegenNativeComponent,
  requireNativeComponent,
  PlatformColor,
  unstable_VirtualView,
  unstable_getScrollParent,
  DeviceEventEmitter,
  DeviceInfo,
  Dimensions,
  DynamicColorIOS,
  Easing,
  EventEmitter,
  I18nManager,
  Image,
  Keyboard,
  LayoutAnimation,
  Linking,
  FlatList,
  ErrorUtils,
  LogBox,
  Modal,
  SectionList,
  VirtualizedList,
  NativeAppEventEmitter,
  NativeComponentRegistry,
  NativeEventEmitter,
  NativeModules,
  PanResponder,
  PermissionsAndroid,
  PixelRatio,
  Platform,
  Pressable,
  PushNotificationIOS,
  ReactNativeVersion,
  SafeAreaView,
  Settings,
  Share,
  StatusBar,
  StyleSheet,
  Systrace,
  Text,
  TextInput,
  ToastAndroid,
  TouchableHighlight,
  TouchableNativeFeedback,
  TouchableOpacity,
  TouchableWithoutFeedback,
  TurboModuleRegistry,
  UIManager,
  UTFSequence,
  Vibration,
  View,
  VirtualViewMode,
  findNodeHandle,
  processColor,
  registerCallableModule,
  unstable_DEFAULT_INITIAL_NUM_TO_RENDER,
  unstable_NativeText,
  unstable_VirtualArray,
  unstable_VirtualColumnGenerator,
  unstable_createVirtualCollectionView,
  unstable_VirtualRow,
  unstable_VirtualColumn,
  experimental_LayoutConformance,
  RootTagContext,
  unstable_NativeView,
  unstable_TextAncestorContext,
  VirtualizedSectionList,
  useAnimatedColor,
  useAnimatedValue,
  useAnimatedValueXY,
  useColorScheme,
  usePressability,
  useWindowDimensions
};

const keyboardLog: any[] = [];
const trees: any = {};
const loads: any = {};
const imageOrigin = env("RN_IMAGE_ORIGIN");
if (!imageOrigin) {
  throw Error("Missing RN_IMAGE_ORIGIN");
}
const images = requestTree(native, createElement, imageOrigin, loads);
const scrolls: any = {};
// A dialog has its size only where the window draws it.
let stand: (dialog: any) => void;
const Stand = component(() => {
  const [dialog, setDialog] = useState<any>(null);
  stand = setDialog;
  return <View>{dialog}</View>;
});
const Trees = component(() => (
  <View>
    {images}
    {keyboardView(native, createElement, keyboardLog)}
    {scrollers(native, createElement, scrolls)}
    {components.map((name: any) => {
      trees[name] ??= {};
      return <View key={name}>{tree(createElement, native, name, trees[name])}</View>;
    })}
    <Stand />
  </View>
));

// Effects need a mounted view, and services such as window sizes need a window.
const Main = component(() => {
  const [turn, setTurn] = useState(1);
  const [boxes, setBoxes] = useState(false);
  const renders: any = useRef([]);
  const log: any = useRef([]);
  renders.current.push(useHooks(native, log.current));
  useEffect(() => {
    if (turn === 1) {
      setTurn(2);
      return;
    }
    const cases: any[] = [
      ...values(native),
      ...animated(native),
      ...keyboard(native, keyboardLog),
      ...platform(native),
      ...services(native, () => trees),
      ...notifications(native),
      ...hooks(native, renders.current),
      ...elements(() => trees, native),
      ...pictures(async (name) => {
        for (let i = 0; i < 100; i++) {
          const log = loads[name];
          if (log && (log.includes("end") || log.includes("error"))) {
            return log;
          }
          await wait(20);
        }
        throw Error(`Incomplete image events for ${name}`);
      }),
      ...pictureCases(pictureHost(native, createElement, renderApplication)),
      ...transferCases(transferHost(native, createElement, renderApplication)),
      ...panCases(panHost(native, createElement, renderApplication)),
      ...cascade(cascadeHost(native, createElement, renderApplication)),
      ...presses(pressHost(native, createElement, renderApplication)),
      ...retention(retentionHost(native, createElement, renderApplication)),
      ...listCases(
        native,
        createElement,
        listHost(native, createElement, renderApplication, useState),
        { useState, useEffect }
      ),
      ...controlCases(
        native,
        createElement,
        controlHost(
          native,
          listHost(native, createElement, renderApplication, useState)
        )
      ),
      ...modalCases(
        native,
        createElement,
        dialogHost(native, createElement, renderApplication, useState),
        async (dialog) => {
          stand(dialog);
          await wait(600);
          return () => stand(null);
        }
      ),
      ...replacedCases(native, createElement, shapeHost(native, renderApplication)),
      ...plainCases(native, createElement, shapeHost(native, renderApplication)),
      ...measureCases(
        native,
        createElement,
        measureHost(
          native,
          listHost(native, createElement, renderApplication, useState)
        )
      ),
      ...lookCases(
        native,
        createElement,
        lookHost(native, listHost(native, createElement, renderApplication, useState))
      ),
      ...methodCases(
        () => scrolls,
        (view) => ({ x: view.scrollLeft, y: view.scrollTop }),
        () => native.Dimensions.get("window").height,
        () => native
      ),
      ...shapeCases(native, imageOrigin),
      ...feedbackCases(
        native,
        createElement,
        holdHost(native, listHost(native, createElement, renderApplication, useState))
      ),
      ...movingCases(
        native,
        createElement,
        moveHost(listHost(native, createElement, renderApplication, useState))
      ),
      ...noticeCases(
        native,
        noticeHost(
          native,
          createElement,
          listHost(native, createElement, renderApplication, useState)
        )
      ),
      ...logCases(native, logHost(native)),
      ...appearCases(
        native,
        createElement,
        imageOrigin,
        appearHost(listHost(native, createElement, renderApplication, useState))
      ),
      ...surroundCases(
        native,
        createElement,
        () => trees,
        launchHost(native, renderApplication),
        drawnHost(listHost(native, createElement, renderApplication, useState))
      ),
      ...phoneCases(
        native,
        askOf(native.NativeModules),
        createElement,
        listHost(native, createElement, renderApplication, useState)
      ),
      ...structureCases(
        native,
        createElement,
        listHost(native, createElement, renderApplication, useState),
        useContext
      ),
      ...tapCases(
        tapHost(
          native,
          createElement,
          listHost(native, createElement, renderApplication, useState)
        )
      ),
      ...interaction(interactionHost(native, createElement, renderApplication)),
      ...editing(editingHost(native, createElement, renderApplication)),
      ...navigation(navigationHost(native, createElement, renderApplication)),
      ...accessibility(readerHost(native, createElement, renderApplication)),
      ...targetCases(targetHost(native, createElement, renderApplication)),
      ...events(eventHost(native, createElement, renderApplication)),
      ...layout(async () => {
        // Many boxes slow the frames that the animation cases need, so they come last.
        setBoxes(true);
        await wait(1000);
        return measured();
      })
    ];
    // RN_CASES matches the names of the cases to try without the others.
    const only = env("RN_CASES");
    const tried = only ? cases.filter(({ id }) => id.match(only)) : cases;
    measure(tried, (line: any) => console.log(line));
  }, [turn]);
  return boxes ? <Boxes /> : <Trees />;
});
const render = createRoot(Main);

export default (
  <window title="react-native" w={800} h={600}>
    <main>{render()}</main>
  </window>
);
