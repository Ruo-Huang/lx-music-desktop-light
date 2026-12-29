// Metadata only. A separate, explicitly selected LX source handles musicUrl.
(() => {
  const source=__source==='wy-list' ? 'wy' : __source, q=encodeURIComponent(__query.trim()), page=Math.max(1,+__page), limit=30
  if (!q || q.length>1500 || page>999) throw Error('请输入较短的搜索词')
  const get=(url,headers='',body='')=>{
    const r=__http(url,body ? 'POST' : 'GET',headers,body,8000)
    if (r.statusCode!==200) throw Error(source+' HTTP '+r.statusCode)
    const raw=r.body.trim().replace(/^\uFEFF/,'')
    try { return JSON.parse(raw) } catch {
      // Some Kuwo catalog responses use single quoted strings. Never eval server input.
      if (source==='kw') return JSON.parse(raw.replace(/'((?:\\.|[^'\\])*)'/g,(_,v)=>
        '"'+v.replace(/\\'/g,"'").replace(/"/g,'\\"')+'"'))
      throw Error('平台没有返回可用的歌曲列表')
    }
  }
  const plain=v=>String(v??'').replace(/<\/?em\b[^>]*>/gi,'').replace(/&amp;/g,'&')
    .replace(/&quot;/g,'"').replace(/&apos;|&#39;/g,"'").replace(/&lt;/g,'<').replace(/&gt;/g,'>').trim()
  const artists=a=>Array.isArray(a) ? a.map(x=>x.name??x.Name??x.singerName??x).join('、') : a
  const pad=n=>String(n).padStart(2,'0')
  const interval=s=>{
    if (/^\d+:\d\d(:\d\d)?$/.test(s)) return s
    return +s>0 ? pad(Math.floor(s/60))+':'+pad(Math.floor(s)%60) : null
  }
  const wyHeaders='Referer: https://music.163.com/'
  if (source==='wy-lists') {
    const result=get('https://music.163.com/api/search/get/web?s='+q+'&type=1000&limit='+limit+'&offset='+(page-1)*limit,wyHeaders).result
    if (!result) throw Error('暂时无法获取公开歌单')
    return JSON.stringify((result.playlists??[]).filter(x=>x.id && x.name).slice(0,limit).map(x=>({
      id:'list_'+x.id,source,name:plain(x.name),singer:plain(x.creator?.nickname),
      interval:String(x.trackCount??0)+' 首',meta:{songId:x.id,albumName:'网易云音乐'}
    })))
  }
  let items, read
  switch(source) {
    case 'wy': {
      if (__source==='wy-list') {
        if (!/^\d+$/.test(q)) throw Error('无效歌单编号')
        const list=get('https://music.163.com/api/v6/playlist/detail?n=500&id='+q,wyHeaders).playlist
        if (!list) throw Error('暂时无法打开该歌单')
        const start=(page-1)*limit
        const ids=list.trackIds?.slice(start,start+limit).map(x=>x.id)??[]
        items=list.tracks?.slice(start,start+limit)??[]
        if (items.length<ids.length) {
          const detail=get('https://music.163.com/api/song/detail/?ids='+encodeURIComponent(JSON.stringify(ids)),wyHeaders)
          if (!Array.isArray(detail.songs)) throw Error('暂时无法读取歌单曲目')
          const byId=new Map(detail.songs.map(x=>[String(x.id),x]))
          items=ids.map(id=>byId.get(String(id)))
        }
      } else {
        const data=get('https://music.163.com/api/search/get/web?s='+q+'&type=1&limit='+limit+'&offset='+(page-1)*limit,wyHeaders)
        items=data.result?.songs ?? (data.result?.songCount===0 ? [] : null)
      }
      read=x=>[x.id,x.name,x.artists??x.ar,(x.album??x.al)?.name,(x.duration??x.dt)/1000,
        {albumId:(x.album??x.al)?.id,picUrl:(x.album??x.al)?.picUrl}]
      break
    }
    case 'tx': {
      const data=get('https://u.y.qq.com/cgi-bin/musicu.fcg','Content-Type: application/json\r\nReferer: https://y.qq.com/',
        JSON.stringify({comm:{ct:19,cv:2151,format:'json',tmeAppID:'qqmusic',uin:'0'},req:{module:'music.search.SearchCgiService',
          method:'DoSearchForQQMusicDesktop',param:{query:__query.trim(),num_per_page:limit,page_num:page,search_type:0,
            grp:1,remoteplace:'txt.newclient.top',searchid:__md5(String(Date.now())+Math.random()).toUpperCase()+'00001'}}}))
      if (Number(data.code) || Number(data.req?.code)) throw Error('QQ 音乐搜索暂不可用，平台代码 '+(data.req?.code || data.code))
      items=data.req?.data?.body?.song?.list
      read=x=>[x.mid,x.title??x.name,x.singer,x.album?.name,x.interval,
        {id:x.id,albumId:x.album?.mid,albumMid:x.album?.mid,strMediaMid:x.file?.media_mid}]
      break
    }
    case 'kg': {
      const data=get('https://songsearch.kugou.com/song_search_v2?platform=AndroidFilter&iscorrection=1&keyword='+q+
        '&hifiquality=0&pagesize='+limit+'&PrivilegeFilter=0&page='+page)
      items=data.data?.lists
      read=x=>[x.Audioid??x.AudioID,x.OriSongName??x.SongName,x.Singers??x.SingerName,x.AlbumName,x.Duration,
        {hash:x.FileHash,albumId:x.AlbumID,albumAudioId:x.MixSongID}]
      break
    }
    case 'kw': {
      const data=get('https://search.kuwo.cn/r.s?client=kt&all='+q+'&pn='+(page-1)+'&rn='+limit+
        '&newver=1&ft=music&cluster=0&encoding=utf8&rformat=json&vermerge=1&mobi=1&issubtitle=1')
      items=data.abslist
      read=x=>[String(x.MUSICRID??x.DC_TARGETID??x.RID??'').replace(/^MUSIC_/,''),x.SONGNAME??x.NAME,
        x.ARTIST,x.ALBUM,x.DURATION,{albumId:x.ALBUMID}]
      break
    }
    case 'mg': {
      const data=get('https://jadeite.migu.cn/music_search/v3/search/searchAll?isCorrect=0&isCopyright=1&searchSwitch='+
        encodeURIComponent('{"song":1,"album":0,"singer":0,"tagSong":1,"mvSong":0,"bestShow":1,"songlist":0,"lyricSong":0}')+
        '&pageSize='+limit+'&text='+q+'&pageNo='+page+'&sort=0&sid=USS','uiVersion: A_music_3.6.1\r\nchannel: 0146921')
      if (!data.songResultData && data.code) throw Error('咪咕搜索暂不可用，平台代码 '+data.code)
      items=data.songResultData?.resultList?.flat()
      read=x=>[x.songId,x.name,x.singerList,x.album,x.duration,{copyrightId:x.copyrightId,albumId:x.albumId,
        lrcUrl:x.lrcUrl,mrcUrl:x.mrcurl,trcUrl:x.trcUrl}]
      break
    }
    default: throw Error('不支持的搜索平台')
  }
  if (!Array.isArray(items)) throw Error(source+' 暂时无法提供搜索结果')
  const songs=[],seen=new Set()
  for (const x of items.slice(0,limit)) {
    if (!x) continue
    const [songId,title,singer,album,time,extra]=read(x)
    if (!songId || !title || source==='kg' && !extra.hash) continue
    const id=source==='kg' ? songId+'_'+extra.hash : source+'_'+songId
    if (seen.has(id)) continue
    seen.add(id)
    const qualitys=[],_qualitys={}
    // Match the v2 quality map consumed by toOldMusicInfo/getPlayQuality in the desktop client.
    const add=(type,bytes,hash)=>{
      if (!type || _qualitys[type]) return
      const size=+bytes>0 ? (+bytes/1048576).toFixed(2)+' MB' : (bytes || null)
      const details=hash ? {size,hash} : {size}
      _qualitys[type]=details
      qualitys.push({type,...details})
    }
    if (source==='kg') {
      for (const [type,key] of [['128k',''],['320k','HQ'],['flac','SQ'],['flac24bit','Res']]) {
        const hash=x[key+'FileHash'],size=x[key+'FileSize']
        if (hash && (size==null || +size>0)) add(type,size,hash)
      }
    } else if (source==='kw') {
      const rates={128:'128k',320:'320k',2000:'flac',4000:'flac24bit'}
      for (const entry of String(x.N_MINFO || '').split(';')) {
        const rate=entry.match(/bitrate:(\d+)/)?.[1]
        add(rates[rate],entry.match(/size:([\w.]+)/)?.[1]?.toUpperCase())
      }
      qualitys.reverse()
    } else if (source==='wy') {
      const max=x.privilege?.maxbr || 0
      for (const [type,track,rate] of [['128k',x.l??x.lMusic,128000],['320k',x.h??x.hMusic,320000],
        ['flac',x.sq??x.sqMusic,999000],['flac24bit',x.hr,Infinity]]) {
        if (max>=rate || track?.size>0 || (type==='flac24bit' && x.privilege?.maxBrLevel==='hires'))
          add(type,track?.size)
      }
    } else if (source==='tx') {
      for (const [type,key] of [['128k','128mp3'],['320k','320mp3'],['flac','flac'],['flac24bit','hires']]) {
        const size=x.file?.['size_'+key]
        if (size>0) add(type,size)
      }
    } else if (source==='mg') {
      const formats={PQ:'128k',HQ:'320k',SQ:'flac',ZQ24:'flac24bit'}
      for (const f of x.audioFormats || []) add(formats[f.formatType],f.asize??f.isize)
    }
    songs.push({id,source,name:plain(title),singer:plain(artists(singer)),interval:interval(time),
      meta:{songId,albumName:plain(album),qualitys,_qualitys,...extra}})
  }
  return JSON.stringify(songs)
})()
