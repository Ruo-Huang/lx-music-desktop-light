// The only host calls available to a source are bounded HTTP and the legacy LX text digest.
(() => {
  const names = { request: 'request', inited: 'inited', updateAlert: 'updateAlert' }
  let handler, capabilities, initDone, lastFailure=''
  const initialized = new Promise(resolve => { initDone=resolve })
  const activeGets=new Map(), queues=new Map(), nextRequest=new Map(), recent=new Map()
  // Startup, token and musicUrl requests share a rate limit. No retries at the transport layer.
  const schedule=(url,method,headers,content,timeout)=>{
    const host=url.split('/')[2]?.toLowerCase()
    const previous=queues.get(host) || Promise.resolve()
    const task=previous.then(async ()=>{
      // Pace cold starts. A token, IP check and version check can exhaust a gateway's burst allowance.
      const begin=Date.now()
      for (const [key,times] of recent) if (times.at(-1)<=begin-10000) recent.delete(key)
      const times=(recent.get(host)||[]).filter(t=>t>begin-10000)
      const wait=Math.max(nextRequest.get(host)||0,times.length>=3 ? times[0]+10000 : 0)-begin
      if (wait>10000) throw Error('HTTP 429，音源限流，请在 '+Math.ceil(wait/1000)+' 秒后重试')
      if (wait>0) await __delay(wait)
      recent.set(host,[...times.slice(-2),Date.now()])
      const response=await __http(url,method,headers,content,timeout)
      const now=Date.now()
      for (const [key,until] of nextRequest) if (until<=now) nextRequest.delete(key)
      let next=now+900
      if (response.statusCode===429) {
        const retry=response.headers.match(/^retry-after:[ \t]*([^\r\n]+)/im)?.[1]?.trim()
        const until=/^\d+$/.test(retry) ? now+Number(retry)*1000 : Date.parse(retry)
        next=until>now ? until : now+8000
      }
      nextRequest.set(host,next)
      return response
    })
    const tail=task.then(()=>{},()=>{})
    queues.set(host,tail)
    return task.finally(()=>{if (queues.get(host)===tail) queues.delete(host)})
  }
  // Several LX scripts probe the same service under multiple aliases on startup.
  const sendHttp=async (url,method,headers,content,timeout)=>{
    if (method!=='GET' || content) return schedule(url,method,headers,content,timeout)
    const key=JSON.stringify([url,headers,timeout])
    if (!activeGets.has(key)) {
      const pending=schedule(url,method,headers,content,timeout)
      activeGets.set(key,pending.finally(()=>activeGets.delete(key)))
    }
    const response=await activeGets.get(key)
    return {...response,raw:response.raw.slice()}
  }
  const tag = name => (__script.match(new RegExp('@' + name + '[ \\t]+([^\\r\\n]+)'))?.[1] || '').trim()
  const rawScript = __script
  const alphabet = 'ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/'
  const bytes = (value, encoding = 'utf8') => {
    if (value instanceof Uint8Array) return value
    if (typeof value !== 'string') return new Uint8Array(value)
    if (encoding === 'hex') return Uint8Array.from(value.match(/../g) || [], v => parseInt(v, 16))
    if (encoding === 'base64') {
      let n = 0, bits = 0
      const out = []
      for (const c of value) {
        const i = alphabet.indexOf(c)
        if (i < 0) continue
        n = (n << 6) | i
        bits += 6
        if (bits >= 8) out.push((n >> (bits -= 8)) & 255)
      }
      return Uint8Array.from(out)
    }
    return Uint8Array.from(unescape(encodeURIComponent(value)), c => c.charCodeAt(0))
  }
  const bufToString = (buffer, encoding = 'utf8') => {
    const data = bytes(buffer)
    if (encoding === 'hex') return Array.from(data, n => n.toString(16).padStart(2, '0')).join('')
    if (encoding === 'base64') {
      let out = ''
      for (let i = 0; i < data.length; i += 3) {
        const n = (data[i] << 16) | (data[i+1] << 8) | (data[i+2] || 0)
        out += alphabet[n >> 18] + alphabet[(n >> 12) & 63] +
          (i+1 < data.length ? alphabet[(n >> 6) & 63] : '=') +
          (i+2 < data.length ? alphabet[n & 63] : '=')
      }
      return out
    }
    return decodeURIComponent(Array.from(data, n => '%' + n.toString(16).padStart(2, '0')).join(''))
  }
  globalThis.console = { log() {}, error() {}, warn() {}, info() {}, debug() {} }
  globalThis.window=globalThis.self=globalThis
  let timerId=0
  const timers=new Set()
  globalThis.setTimeout=(fn,ms,...args)=>{
    const id=++timerId
    timers.add(id)
    __delay(ms|0).then(()=>{ if (timers.delete(id)) fn(...args) })
    return id
  }
  globalThis.clearTimeout=id=>timers.delete(id)
  globalThis.btoa = s => bufToString(Uint8Array.from(s, c => c.charCodeAt(0)), 'base64')
  globalThis.atob = s => Array.from(bytes(s, 'base64'), c => String.fromCharCode(c)).join('')
  globalThis.lx = {
    EVENT_NAMES: names, env: 'desktop', version: '2.0.0',
    currentScriptInfo: { name: tag('name') || __name, version: tag('version'), author: tag('author'),
      homepage: tag('homepage'), description: tag('description'), rawScript },
    utils: { buffer: { from: bytes, bufToString }, crypto: { md5: s => __md5(String(s)) } },
    async on(type, cb) {
      if (type !== names.request || typeof cb !== 'function') throw Error('不支持的音源事件')
      handler = cb
    },
    async send(type, data) {
      if (type === names.updateAlert) return
      if (type !== names.inited || capabilities) throw Error('不支持或重复的初始化事件')
      capabilities = data?.sources || {}
      initDone()
    },
    request(url, options, callback) {
      let canceled = false
      Promise.resolve().then(async () => {
        if (canceled) return
        let response
        try {
          const { method='GET', body='', timeout=10000, form } = options || {}
          const headers={...options?.headers}
          let content = typeof body === 'string' ? body : JSON.stringify(body)
          if (!body && form) {
            content = Object.entries(form).map(([k,v]) => encodeURIComponent(k)+'='+encodeURIComponent(v)).join('&')
            headers['Content-Type'] = 'application/x-www-form-urlencoded'
          }
          const fields = Object.entries(headers).map(([key,v]) => {
            if (!/^[\w-]+$/.test(key) || /[\r\n\0]/.test(v)) throw Error('请求头格式错误')
            return key + ': ' + v
          }).join('\r\n')
          response = await sendHttp(String(url),method.toUpperCase(),fields,content,timeout)
          if (canceled) return
          response.statusMessage=response.headers.split('\r\n')[0].match(/^HTTP\/\S+ \d+ (.*)/)?.[1] || ''
          response.headers = Object.fromEntries(response.headers.split('\r\n').filter(x => x.includes(':')).map(line => {
            const i=line.indexOf(':')
            return [line.slice(0,i).toLowerCase(),line.slice(i+1).trim()]
          }))
          try { response.body = JSON.parse(response.body.replace(/^\uFEFF/,'')) } catch {}
          const code=response.body?.code
          if (response.statusCode===429) {
            lastFailure='音源服务限流（HTTP 429），请稍后重试'
          } else if (response.statusCode===404)
            lastFailure='音源接口返回 HTTP 404，请更新或切换音源'
          else if (Number(code)===1405 && /appid/i.test(response.body.msg || response.body.message || ''))
            lastFailure='平台拒绝音源的 appId（1405），请使用已正确配置的授权音源'
          else if (response.statusCode>=400) lastFailure='音源服务返回 HTTP '+response.statusCode
          else if (/^-?\d{1,9}$/.test(code) && +code!==0 && +code!==200)
            lastFailure='音源服务返回代码 '+code
        } catch (error) {
          if (!canceled) {
            lastFailure=error.message
            callback.call(globalThis.lx,error,null,null)
          }
          return
        }
        callback.call(globalThis.lx,null,response,response.body)
      })
      return () => { canceled = true }
    }
  }
  const ready = async () => {
    await initialized
    if (!handler || !capabilities) throw Error('未收到 LX 音源初始化事件')
    const sources = ['kw','kg','tx','wy','mg'].filter(s =>
      capabilities[s]?.type==='music' && capabilities[s].actions?.includes('musicUrl'))
    if (!sources.length) throw Error('音源不支持 musicUrl')
    return sources
  }
  globalThis.__inspect = async () => (await ready()).join(', ')
  globalThis.__resolve = async (action='musicUrl') => {
    lastFailure=''
    const song = JSON.parse(__song)
    const source = song.source
    const m = song.meta
    if (!(await ready()).includes(source)) throw Error('当前音源不支持 ' + source)
    if (!m?.songId) throw Error('缺少歌曲 ID，请重新搜索歌曲')
    const options=['128k','320k','flac','flac24bit'].filter(q=>capabilities[source].qualitys?.includes(q))
    if (!options.length) throw Error('音源未声明该平台可用的音质')
    const types=m.qualitys || [], _types=m._qualitys || Object.fromEntries(types.map(t=>[t.type,t]))
    // Original LX calls getMusicUrl(toOldMusicInfo(song), getPlayQuality(...)).
    const type=__quality==='auto'
      ? (_types['320k'] && options.includes('320k') ? '320k' :
        options.includes('128k') ? '128k' : options.find(q=>_types[q]) || options[0])
      : __quality
    if (!options.includes(type)) throw Error('音源不支持所选音质，请改用自动')
    const musicInfo={name:song.name,singer:song.singer,source,songmid:m.songId,interval:song.interval,
      albumName:m.albumName,img:m.picUrl??'',typeUrl:{},albumId:m.albumId,types,_types}
    if (source==='kg') Object.assign(musicInfo,{hash:m.hash,albumAudioId:m.albumAudioId})
    if (source==='tx') Object.assign(musicInfo,{strMediaMid:m.strMediaMid,albumMid:m.albumMid,songId:m.id})
    if (source==='mg') Object.assign(musicInfo,{copyrightId:m.copyrightId,lrcUrl:m.lrcUrl,mrcUrl:m.mrcUrl,trcUrl:m.trcUrl})
    if (action==='lyric') {
      if (!capabilities[source].actions.includes(action)) return ''
      const result=await handler.call(globalThis.lx,{source,action,info:{type,musicInfo}})
      const fields={}
      for (const k of ['lyric','tlyric','rlyric','lxlyric'])
        if (typeof result?.[k]==='string' && result[k].length<=262144) fields[k]=result[k]
      return JSON.stringify(fields)
    }
    try {
      const result=await handler.call(globalThis.lx,{source,action:'musicUrl',info:{type,musicInfo}})
      const url=typeof result==='string' ? result : result?.url
      if (typeof url!=='string' || !url.trim()) throw Error(lastFailure || '音源未返回播放地址')
      return type+'\n'+url.trim()
    } catch (err) {
      let reason=String(err?.message ?? err ?? '').trim()
      if (/1405/.test(reason) && /appid/i.test(reason))
        reason='平台拒绝音源的 appId（1405），请使用已正确配置的授权音源'
      if (/429|404/.test(reason) && /HTTP (429|404)/.test(lastFailure)) reason=lastFailure
      if (!reason || reason==='Error' || reason==='undefined')
        reason=lastFailure || '脚本没有提供失败原因，请检查音源服务或切换音源'
      // Do not echo response JSON, access tokens or signed URLs in the player UI.
      reason=reason.split(/[\r\n{]/,1)[0].replace(/https?:\/\/\S+/gi,'[地址已隐藏]')
        .replace(/(Bearer\s+|(?:token|secret|api[_-]?key)\s*[:=]\s*)\S+/gi,'$1***')
      throw source+' · '+type+' · '+(reason || '音源未提供可用的播放地址')
    }
  }
})()
