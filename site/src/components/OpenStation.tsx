import { useRef, useState } from 'react'
import { create } from 'zustand'
import { entriesFromDrop, entriesFromFiles, importStation, readArchiveFile, type Entry, type ImportedStation } from '../importStation'
import { ARCHIVE_ACCEPT } from '../readAnyArchive'
import { useStation } from '../store'
import { Fault } from './Controls'

/** One station in a dropped mod that holds several. */
export interface StationChoice {
  path: string
  label: string
}

interface Picker {
  entries: Entry[]
  list: StationChoice[]
  done: string[]
}

/**
 * The open multi-station mod, kept outside the component: converting a station switches the page to
 * the form, which unmounts this one, and the list has to be there when the player comes back for
 * the next station.
 */
const usePicker = create<{ mod: Picker | null; setMod: (f: (m: Picker | null) => Picker | null) => void }>((set) => ({
  mod: null,
  setMod: (f) => set((s) => ({ mod: f(s.mod) })),
}))

/**
 * Reads a station mod (its .zip, or its folder) into the form, through whichever importer is given:
 * a RadioXL station, or a RadioExt one. Opening over a station that already has work asks first,
 * since the form holds one station. With `choices`, a mod that holds more than one station lists
 * them, and each is converted from that list without dropping the mod again.
 */
export function OpenStation(props: {
  hasWork: boolean
  onOpened: (name: string) => void
  /** What the drop zone says before the zip and folder buttons. */
  prompt?: string
  busyLabel?: string
  importer?: (entries: Entry[], choice?: string) => Promise<ImportedStation>
  choices?: (entries: Entry[]) => Promise<StationChoice[]>
}) {
  const openStation = useStation((s) => s.openStation)
  const zipPicker = useRef<HTMLInputElement>(null)
  const folderPicker = useRef<HTMLInputElement>(null)
  const [over, setOver] = useState(false)
  const [busy, setBusy] = useState(false)
  const [error, setError] = useState<string | null>(null)
  const [pending, setPending] = useState<{ station: ImportedStation; choice?: string } | null>(null)
  const mod = usePicker((s) => (props.choices ? s.mod : null))
  const setMod = usePicker((s) => s.setMod)

  const apply = (station: ImportedStation, choice?: string) => {
    openStation(station)
    setPending(null)
    if (choice) setMod((m) => (m && !m.done.includes(choice) ? { ...m, done: [...m.done, choice] } : m))
    props.onOpened([station.frequency, station.stationName].filter(Boolean).join(' ') || station.cname)
  }

  const convert = async (entries: Entry[], choice?: string) => {
    const station = await (props.importer ?? importStation)(entries, choice)
    if (props.hasWork) setPending({ station, choice })
    else apply(station, choice)
  }

  const run = async (work: () => Promise<void>) => {
    setBusy(true)
    setError(null)
    try {
      await work()
    } catch (e) {
      setError((e as Error).message)
    } finally {
      setBusy(false)
    }
  }

  const read = (load: () => Promise<Entry[]>) =>
    run(async () => {
      const entries = await load()
      const list = props.choices ? await props.choices(entries) : []
      if (list.length > 1) {
        setPending(null)
        setMod(() => ({ entries, list, done: [] }))
        return
      }
      if (props.choices) setMod(() => null)
      await convert(entries)
    })

  return (
    <div className="open-station">
      <div
        className={`drop ink-frame${over ? ' over' : ''}`}
        onDragOver={(e) => {
          e.preventDefault()
          setOver(true)
        }}
        onDragLeave={() => setOver(false)}
        onDrop={(e) => {
          e.preventDefault()
          setOver(false)
          const items = e.dataTransfer.items
          read(() => entriesFromDrop(items))
        }}
      >
        <span>
          {busy
            ? (props.busyLabel ?? 'Reading the station...')
            : (props.prompt ?? 'Edit a RadioXL station: drop its download or folder here, or choose a')}
        </span>
        {!busy && (
          <>
            <button type="button" className="link" onClick={() => zipPicker.current?.click()}>
              zip or rar
            </button>
            <span>or</span>
            <button type="button" className="link" onClick={() => folderPicker.current?.click()}>
              folder
            </button>
          </>
        )}
        <input
          ref={zipPicker}
          type="file"
          accept={ARCHIVE_ACCEPT}
          hidden
          onChange={(e) => {
            const f = e.target.files?.[0]
            e.target.value = ''
            if (f) read(() => readArchiveFile(f))
          }}
        />
        <input
          ref={folderPicker}
          type="file"
          hidden
          {...({ webkitdirectory: '' } as object)}
          onChange={(e) => {
            const files = [...(e.target.files ?? [])]
            e.target.value = ''
            if (files.length) read(async () => entriesFromFiles(files))
          }}
        />
      </div>

      {error && <Fault>{error}</Fault>}
      {mod && (
        <div className="open-choices">
          <span>
            This mod holds {mod.list.length} stations. Convert one, build its zip, then come back to this tab for the next.
          </span>
          <ul>
            {mod.list.map((c) => (
              <li key={c.path}>
                <button
                  type="button"
                  className="ink-frame remove-all"
                  disabled={busy}
                  onClick={() => run(() => convert(mod.entries, c.path))}
                >
                  {c.label}
                </button>
                {mod.done.includes(c.path) && <span className="open-choice-done">converted</span>}
              </li>
            ))}
          </ul>
        </div>
      )}
      {pending && (
        <div className="open-confirm">
          <span>
            Replace the station in the form with{' '}
            {[pending.station.frequency, pending.station.stationName].filter(Boolean).join(' ') || pending.station.cname}?
          </span>
          <button type="button" className="ink-frame remove-all confirm" onClick={() => apply(pending.station, pending.choice)}>
            Replace
          </button>
          <button type="button" className="ink-frame remove-all" onClick={() => setPending(null)}>
            Cancel
          </button>
        </div>
      )}
    </div>
  )
}
