/// <reference types="vite/client" />

declare module '*.vue' {
  import type { DefineComponent } from 'vue'
  const component: DefineComponent<{}, {}, any>
  export default component
}

interface Window {
  EspBridge?: {
    state(): string
    call(action: string, payloadJson: string): string
    log(msg: string): void
    /** 鼠标快速通道：纯数值，fire-and-forget */
    mouse?(dx: number, dy: number): void
    /** 手柄快速通道：x,y,z,rz 摇杆 0..255；hat 0..8；btn 12 位位图；rx,ry 扳机 0..255 */
    gamepad?(x: number, y: number, z: number, rz: number, hat: number, btn: number, rx: number, ry: number): void
    /** 遥控器：kind 0=点按 1=按下 2=松开 */
    remote?(usage: number, kind: number): void
  }
  __espEmit?: (type: string, payload: unknown) => void
  __espTheme?: (mode: string, dark: boolean) => void
  __espInsets?: (top: number, bottom: number, ime: number) => void
  __espBack?: () => boolean
}
