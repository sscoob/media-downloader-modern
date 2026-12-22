/*
 *  Media Downloader Modern: presentation layer on top of Media Downloader.
 *  Licensed under GPLv2+, same as the rest of the project.
 */

#include "theme.h"
#include "widgets.h"
#include "textparse.h"

#include "ui_mainwindow.h"

#include <QApplication>
#include <QButtonGroup>
#include <QCheckBox>
#include <QClipboard>
#include <QItemSelectionModel>
#include <QKeyEvent>
#include <QLineEdit>
#include <QPointer>
#include <QPushButton>
#include <QShortcut>
#include <QStyle>

namespace modern
{
namespace
{
	QHBoxLayout * buttonRow( const QList< QWidget * >& widgets )
	{
		auto m = new QHBoxLayout() ;

		m->setSpacing( 8 ) ;
		m->addStretch() ;

		for( auto it : widgets ){

			m->addWidget( it ) ;
		}

		return m ;
	}

	QVBoxLayout * advancedLayout( QFrame * frame )
	{
		auto m = new QVBoxLayout( frame ) ;

		m->setContentsMargins( 18,14,14,14 ) ;
		m->setSpacing( 10 ) ;

		return m ;
	}

	QHBoxLayout * header( const QString& title,QWidget * page,QTableWidget * table,const QList< QWidget * >& buttons,
			      const std::function< int() >& retryFailed,const std::function< int() >& clearDone )
	{
		auto m = new QHBoxLayout() ;

		m->setSpacing( 8 ) ;

		auto titles = new QVBoxLayout() ;

		titles->setSpacing( 2 ) ;
		titles->addWidget( heading( title,page ) ) ;
		titles->addWidget( listSummaryBar( table,page,retryFailed,clearDone ) ) ;

		m->addLayout( titles,1 ) ;

		for( auto it : buttons ){

			m->addWidget( it ) ;
		}

		return m ;
	}

	void bindDeleteKey( QTableWidget * table )
	{
		auto del = new QShortcut( QKeySequence( Qt::Key_Delete ),table ) ;
		del->setContext( Qt::WidgetShortcut ) ;

		QObject::connect( del,&QShortcut::activated,table,[ table ](){

			auto win = table->window() ;

			if( win && !hasActiveOverlay( win ) ){

				QKeyEvent ev( QEvent::KeyPress,Qt::Key_D,Qt::ControlModifier ) ;
				QApplication::sendEvent( win,&ev ) ;
			}
		} ) ;
	}

	struct ListBarConfig
	{
		int firstItemRow = 0 ;
		QCheckBox * monitorClipboard = nullptr ;
		std::function< void() > importList ;
		std::function< void() > exportList ;
		std::function< void() > downloadSelected ;
	} ;

	class EmptyBatchViewportFilter : public QObject
	{
	public:
		EmptyBatchViewportFilter( QTableWidget * table,QAbstractButton * pasteBtn,std::function< void() > importList ) :
			QObject( table->viewport() ),
			m_table( table ),
			m_pasteBtn( pasteBtn ),
			m_importList( std::move( importList ) )
		{
			table->viewport()->installEventFilter( this ) ;
		}
		bool eventFilter( QObject *,QEvent * e ) override
		{
			if( e->type() == QEvent::MouseButtonDblClick && m_table && m_table->rowCount() == 0 ){

				const auto clip = QApplication::clipboard() ;
				const QString text = clip ? clip->text() : QString() ;

				if( !parseWebLinks( text ).isEmpty() ){

					if( m_pasteBtn && m_pasteBtn->isEnabled() ){

						m_pasteBtn->click() ;
					}

				}else if( m_importList ){

					m_importList() ;
				}

				return true ;
			}

			return false ;
		}
	private:
		QPointer< QTableWidget > m_table ;
		QPointer< QAbstractButton > m_pasteBtn ;
		std::function< void() > m_importList ;
	} ;

	enum class FilterStatus
	{
		All = 0,
		Active = 1,
		Failed = 2,
		Done = 3
	} ;

	QWidget * buildListToolbar( QWidget * page,QTableWidget * table,const ListBarConfig& cfg )
	{
		auto bar = new QWidget( page ) ;
		auto layout = new QHBoxLayout( bar ) ;

		layout->setContentsMargins( 0,2,0,2 ) ;
		layout->setSpacing( 8 ) ;

		auto filterGroup = new QWidget( bar ) ;
		auto filterLayout = new QHBoxLayout( filterGroup ) ;

		filterLayout->setContentsMargins( 0,0,0,0 ) ;
		filterLayout->setSpacing( 6 ) ;

		auto search = new QLineEdit( filterGroup ) ;

		search->setPlaceholderText( QObject::tr( "Search list" ) ) ;
		search->setClearButtonEnabled( true ) ;
		search->setProperty( "modernSearch",true ) ;
		search->setMinimumWidth( 100 ) ;
		search->setAccessibleName( search->placeholderText() ) ;
		search->setMaximumWidth( 260 ) ;

		auto esc = new QShortcut( QKeySequence( Qt::Key_Escape ),search ) ;
		esc->setContext( Qt::WidgetShortcut ) ;
		QObject::connect( esc,&QShortcut::activated,search,[ search ](){ search->clear() ; } ) ;

		filterLayout->addWidget( search ) ;

		auto statusGroup = new QButtonGroup( filterGroup ) ;
		statusGroup->setExclusive( true ) ;

		auto makeChip = [ & ]( const QString& label,FilterStatus id,bool checked ){

			auto b = new QPushButton( label,filterGroup ) ;

			b->setCheckable( true ) ;
			b->setChecked( checked ) ;
			b->setProperty( prop::modern,"chip" ) ;
			b->setCursor( Qt::PointingHandCursor ) ;
			statusGroup->addButton( b,static_cast< int >( id ) ) ;
			filterLayout->addWidget( b ) ;

			return b ;
		} ;

		auto all = makeChip( QObject::tr( "All" ),FilterStatus::All,true ) ;
		QObject::connect( esc,&QShortcut::activated,all,[ all ](){ all->setChecked( true ) ; } ) ;
		makeChip( QObject::tr( "Active" ),FilterStatus::Active,false ) ;
		makeChip( QObject::tr( "Failed" ),FilterStatus::Failed,false ) ;
		makeChip( QObject::tr( "Done" ),FilterStatus::Done,false ) ;

		layout->addWidget( filterGroup ) ;
		layout->addStretch( 1 ) ;

		QPushButton * downloadSelBtn = nullptr ;

		if( cfg.downloadSelected ){

			downloadSelBtn = new QPushButton( QObject::tr( "Download selected" ),bar ) ;
			setRole( downloadSelBtn,Role::Ghost,"download" ) ;
			downloadSelBtn->hide() ;

			auto fn = cfg.downloadSelected ;
			QObject::connect( downloadSelBtn,&QPushButton::clicked,bar,[ fn ](){ fn() ; } ) ;
			layout->addWidget( downloadSelBtn ) ;
		}

		QPushButton * autoCatchBtn = nullptr ;

		if( cfg.monitorClipboard ){

			autoCatchBtn = new QPushButton( QObject::tr( "Auto-catch" ),bar ) ;
			autoCatchBtn->setCheckable( true ) ;
			autoCatchBtn->setProperty( prop::modern,"chip" ) ;
			autoCatchBtn->setCursor( Qt::PointingHandCursor ) ;
			autoCatchBtn->setToolTip( QObject::tr( "Automatically add copied links to Batch" ) ) ;
			setRole( autoCatchBtn,Role::Ghost,"clipboard-paste" ) ;

			QPointer< QCheckBox > cbPtr( cfg.monitorClipboard ) ;
			QPointer< QPushButton > btnPtr( autoCatchBtn ) ;

			auto syncBadge = [ btnPtr ]( bool checked ){

				if( btnPtr && btnPtr->property( prop::badge ).toBool() != checked ){

					btnPtr->setProperty( prop::badge,checked ) ;
					btnPtr->update() ;
				}
			} ;

			autoCatchBtn->setChecked( cfg.monitorClipboard->isChecked() ) ;
			syncBadge( cfg.monitorClipboard->isChecked() ) ;

			QObject::connect( autoCatchBtn,&QPushButton::toggled,bar,[ cbPtr,syncBadge ]( bool checked ){

				if( cbPtr && cbPtr->isChecked() != checked ){

					cbPtr->setChecked( checked ) ;
				}

				syncBadge( checked ) ;
			} ) ;

			QObject::connect( cfg.monitorClipboard,&QCheckBox::toggled,bar,[ btnPtr,syncBadge ]( bool checked ){

				if( btnPtr && btnPtr->isChecked() != checked ){

					btnPtr->setChecked( checked ) ;
				}

				syncBadge( checked ) ;
			} ) ;

			layout->addWidget( autoCatchBtn ) ;
		}

		if( cfg.importList ){

			auto importBtn = new QPushButton( QObject::tr( "Import" ),bar ) ;
			setRole( importBtn,Role::Ghost,"upload" ) ;

			auto fn = cfg.importList ;
			QObject::connect( importBtn,&QPushButton::clicked,bar,[ fn ](){ fn() ; } ) ;
			layout->addWidget( importBtn ) ;
		}

		QPushButton * exportBtn = nullptr ;

		if( cfg.exportList ){

			exportBtn = new QPushButton( QObject::tr( "Export" ),bar ) ;
			setRole( exportBtn,Role::Ghost,"save" ) ;

			auto fn = cfg.exportList ;
			QObject::connect( exportBtn,&QPushButton::clicked,bar,[ fn ](){ fn() ; } ) ;
			layout->addWidget( exportBtn ) ;
		}

		for( auto button : bar->findChildren< QPushButton * >( QString(),Qt::FindDirectChildrenOnly ) ){

			compactAction( page,button ) ;
		}

		QPointer< QTableWidget > tablePtr( table ) ;
		QPointer< QWidget > filterGroupPtr( filterGroup ) ;
		QPointer< QLineEdit > searchPtr( search ) ;
		QPointer< QButtonGroup > statusGroupPtr( statusGroup ) ;
		QPointer< QPushButton > exportPtr( exportBtn ) ;
		QPointer< QPushButton > downloadSelPtr( downloadSelBtn ) ;
		const int firstItemRow = cfg.firstItemRow ;

		auto updateSelectedBtn = [ tablePtr,downloadSelPtr,firstItemRow ](){

			if( !tablePtr || !downloadSelPtr ){

				return ;
			}

			int count = 0 ;
			for( const auto& range : tablePtr->selectedRanges() ){

				if( range.leftColumn() > 1 || range.rightColumn() < 1 ){

					continue ;
				}

				for( int i = qMax( firstItemRow,range.topRow() ) ; i <= range.bottomRow() && count < 2 ; ++i ){

					if( !tablePtr->isRowHidden( i ) ){

						++count ;
					}
				}
			}

			downloadSelPtr->setVisible( count >= 2 ) ;
		} ;

		auto scheduleSelection = later( bar,0,updateSelectedBtn ) ;
		auto applyFilter = [ tablePtr,filterGroupPtr,searchPtr,statusGroupPtr,exportPtr,scheduleSelection,firstItemRow ]( int first,int last ){

			if( !tablePtr || !filterGroupPtr || !searchPtr || !statusGroupPtr ){

				return ;
			}

			const int rows = tablePtr->rowCount() ;
			const bool hasItems = rows > firstItemRow ;

			filterGroupPtr->setVisible( hasItems ) ;

			if( exportPtr ){

				exportPtr->setEnabled( hasItems ) ;
			}

			const QString query = searchPtr->text().trimmed() ;
			const auto status = static_cast< FilterStatus >( statusGroupPtr->checkedId() ) ;
			auto sel = tablePtr->selectionModel() ;
			auto model = tablePtr->model() ;

			QItemSelection deselect ;
			for( int i = qMax( first,firstItemRow ) ; i < rows && i <= last ; i++ ){

				auto item0 = tablePtr->item( i,0 ) ;
				auto item1 = tablePtr->item( i,1 ) ;
				if( !item1 ){

					continue ;
				}

				bool matchesSearch = true ;

				if( !query.isEmpty() ){

					const bool inCol1 = item1->text().contains( query,Qt::CaseInsensitive ) ;
					const bool inTitle = ( item0 && item0->data( TitleRole ).toString().contains( query,Qt::CaseInsensitive ) ) ||
							     ( item1->data( TitleRole ).toString().contains( query,Qt::CaseInsensitive ) ) ;
					const bool inUrl = ( item0 && item0->data( UrlRole ).toString().contains( query,Qt::CaseInsensitive ) ) ||
							   ( item1->data( UrlRole ).toString().contains( query,Qt::CaseInsensitive ) ) ;

					matchesSearch = inCol1 || inTitle || inUrl ;
				}

				bool matchesStatus = true ;

				if( status != FilterStatus::All ){

					const QString stateStr = item1 ? item1->data( StateRole ).toString()
								       : ( item0 ? item0->data( StateRole ).toString() : QString() ) ;
					const RowState st = rowStateFromString( stateStr ) ;

					if( status == FilterStatus::Active ){

						matchesStatus = ( st == RowState::Running || st == RowState::NotStarted ) ;

					}else if( status == FilterStatus::Failed ){

						matchesStatus = ( st == RowState::Failed || st == RowState::Cancelled ) ;

					}else if( status == FilterStatus::Done ){

						matchesStatus = ( st == RowState::Succeeded ) ;
					}
				}

				const bool shouldHide = !( matchesSearch && matchesStatus ) ;
				const bool filtered = item1->data( FilterHiddenRole ).toBool() ;
				const bool hidden = tablePtr->isRowHidden( i ) ;

				// A controller or the user can also hide a row.
				if( hidden && !filtered ){

					continue ;
				}

				if( shouldHide != filtered ){

					item1->setData( FilterHiddenRole,shouldHide ) ;
				}

				if( hidden != shouldHide ){

					tablePtr->setRowHidden( i,shouldHide ) ;
				}

				if( shouldHide && sel && model && sel->rowIntersectsSelection( i,QModelIndex() ) ){

					deselect.select( model->index( i,0 ),model->index( i,tablePtr->columnCount() - 1 ) ) ;
				}
			}

			if( !deselect.isEmpty() ){

				sel->select( deselect,QItemSelectionModel::Deselect ) ;
			}

			refreshEmptyState( tablePtr ) ;
			scheduleSelection() ;
		} ;

		auto refresh = [ tablePtr,applyFilter ](){

			if( tablePtr ){

				applyFilter( 0,tablePtr->rowCount() - 1 ) ;
			}
		} ;

		QObject::connect( search,&QLineEdit::textChanged,bar,refresh ) ;
		for( auto btn : statusGroup->buttons() ){

			QObject::connect( btn,&QAbstractButton::toggled,bar,[ refresh ]( bool checked ){

				if( checked ){

					refresh() ;
				}
			} ) ;
		}

		QObject::connect( table->selectionModel(),&QItemSelectionModel::selectionChanged,bar,scheduleSelection ) ;
		auto model = table->model() ;
		QObject::connect( model,&QAbstractItemModel::dataChanged,bar,
			[ applyFilter,searchPtr,statusGroupPtr ]( const QModelIndex& a,const QModelIndex& b,const QVector< int >& roles ){

			if( !searchPtr || !statusGroupPtr || ( roles.size() == 1 && roles.first() == FilterHiddenRole ) ){

				return ;
			}

			if( !searchPtr->text().isEmpty() || statusGroupPtr->checkedId() != 0 ){

				applyFilter( a.row(),b.row() ) ;
			}
		} ) ;

		auto deferredApply = later( bar,40,refresh ) ;
		QObject::connect( model,&QAbstractItemModel::rowsInserted,bar,
			[ applyFilter ]( const QModelIndex&,int first,int last ){ applyFilter( first,last ) ; } ) ;
		QObject::connect( model,&QAbstractItemModel::rowsRemoved,bar,deferredApply ) ;
		QObject::connect( model,&QAbstractItemModel::modelReset,bar,deferredApply ) ;
		refresh() ;

		return bar ;
	}

	void bindTimeNormalize( QLineEdit * edit )
	{
		if( !edit ){

			return ;
		}

		QPointer< QLineEdit > ptr( edit ) ;

		QObject::connect( edit,&QLineEdit::editingFinished,edit,[ ptr ](){

			if( !ptr ){

				return ;
			}

			bool ok = false ;
			const QString norm = normalizeTimeStamp( ptr->text(),&ok ) ;

			if( ok && norm != ptr->text() ){

				ptr->setText( norm ) ;
			}
		} ) ;
	}
}

void buildBatchPage( Ui::MainWindow& ui,const std::function< int() >& retryFailed,const std::function< int() >& clearDone )
{
	ShellActions actions ;
	actions.retryBatchFailed = retryFailed ;
	actions.clearBatchDone = clearDone ;

	buildBatchPage( ui,actions ) ;
}

void buildBatchPage( Ui::MainWindow& ui,const ShellActions& actions )
{
	auto page = ui.tabBatchDownloader ;

	ui.pbBDQuit->hide() ;
	ui.labelBDEnterUrl->setMaximumSize( 0,0 ) ;

	setRole( ui.pbBDPasteClipboard,Role::Icon,"clipboard-paste" ) ;
	setRole( ui.pbBDAdd,Role::Secondary,"plus" ) ;
	setRole( ui.pbBDDownload,Role::Primary,"download" ) ;
	setRole( ui.pbBDCancel,Role::Danger,"x" ) ;
	setRole( ui.pbBDOptionsHistory,Role::Icon,"history" ) ;
	setRole( ui.pbBDOptionsDownload,Role::Icon,"settings" ) ;

	relabel( ui.pbBDAdd,"Add Url To List",QObject::tr( "Add" ) ) ;
	relabel( ui.pbBDDownload,"Download",QObject::tr( "Download all" ) ) ;
	relabel( ui.labelBDEnterOptions,"Download Options:",QObject::tr( "Options" ) ) ;
	relabel( ui.labelBDEngineName,"Engine Name:",QObject::tr( "Engine" ) ) ;

	hideWhenDisabled( ui.pbBDCancel ) ;

	auto m = pageLayout( page ) ;

	auto field = urlField( page,ui.lineEditBDUrl,QObject::tr( "Paste a link, then press Add" ),
			       { ui.pbBDPasteClipboard,ui.pbBDAdd } ) ;

	auto advanced = card( page ) ;
	auto a        = advancedLayout( advanced ) ;

	auto monitor = new QLabel( QObject::tr( "Watch clipboard" ),advanced ) ;

	ui.cbBDMonitorClipboardContent->setAccessibleName( ui.cbBDMonitorClipboardContent->toolTip() ) ;

	auto help = caption( QObject::tr( "Links you copy are added to the list on their own" ),advanced ) ;

	a->addWidget( formRow( advanced,ui.labelBDEngineName,{ ui.cbEngineTypeBD } ) ) ;
	a->addWidget( formRow( advanced,ui.labelBDEnterOptions,{ ui.lineEditBDUrlOptions,ui.pbBDOptionsHistory,ui.pbBDOptionsDownload } ) ) ;
	a->addWidget( formRow( advanced,monitor,{ help,ui.cbBDMonitorClipboardContent } ) ) ;

	auto formats = formatBar( page,ui.lineEditBDUrlOptions,ui.cbEngineTypeBD,ui.pbBDOptions,advanced ) ;

	styleTable( ui.tableWidgetBD ) ;

	RowCardActions rowActions ;
	rowActions.retry  = actions.retryBatchRow ;
	rowActions.open   = actions.openBatchRow ;
	rowActions.reveal = actions.revealBatchRow ;
	rowActions.remove = actions.removeBatchRow ;
	rowActions.cancel = actions.cancelBatchRow ;

	installRowDelegate( ui.tableWidgetBD,rowActions ) ;
	bindDeleteKey( ui.tableWidgetBD ) ;
	emptyState( ui.tableWidgetBD,"list-plus",QObject::tr( "Your list is empty" ),
		    QObject::tr( "Add links above. Right click here for more actions." ) ) ;

	new EmptyBatchViewportFilter( ui.tableWidgetBD,ui.pbBDPasteClipboard,actions.importBatchList ) ;

	ListBarConfig barCfg ;
	barCfg.firstItemRow     = 0 ;
	barCfg.monitorClipboard = ui.cbBDMonitorClipboardContent ;
	barCfg.importList       = actions.importBatchList ;
	barCfg.exportList       = actions.exportBatchList ;
	barCfg.downloadSelected = actions.batchDownloadSelected ;

	auto listBar = buildListToolbar( page,ui.tableWidgetBD,barCfg ) ;

	m->addLayout( header( QObject::tr( "Download many at once" ),page,ui.tableWidgetBD,{ ui.pbBDCancel,ui.pbBDDownload },actions.retryBatchFailed,actions.clearBatchDone ) ) ;
	m->addSpacing( 4 ) ;
	m->addWidget( field ) ;
	m->addWidget( formats ) ;
	m->addWidget( listBar ) ;
	m->addWidget( ui.tableWidgetBD,1 ) ;

	// Full page view with formats, subtitles, comments or the history of a list entry
	auto frame = new QVBoxLayout( ui.BDFrame ) ;

	frame->setContentsMargins( 32,28,32,24 ) ;
	frame->setSpacing( 14 ) ;

	ui.BDFrame->setFrameShape( QFrame::NoFrame ) ;

	setRole( ui.pbBatchDownloaderSet,Role::Primary ) ;
	setRole( ui.pbCancelBatchDownloder,Role::Secondary ) ;

	styleTable( ui.TableWidgetBatchDownloaderList,44 ) ;
	installPlainRows( ui.TableWidgetBatchDownloaderList ) ;

	frame->addWidget( ui.TableWidgetBatchDownloaderList,1 ) ;
	frame->addLayout( buttonRow( { ui.pbCancelBatchDownloder,ui.pbBatchDownloaderSet } ) ) ;

	closeOnEscape( fullPageOverlay( page,ui.BDFrame ),ui.pbCancelBatchDownloder ) ;

	// Rename and time interval dialogs share one backdrop and their buttons
	auto dialog = overlay( page,ui.labelWidgetOverMainTable ) ;

	closeOnEscape( dialog,ui.pbCancelSetTimeInterval ) ;

	auto d = new QVBoxLayout( dialog ) ;

	d->setContentsMargins( 24,22,24,22 ) ;
	d->setSpacing( 12 ) ;

	auto line = []( QLabel * label,QWidget * w ){

		label->setAlignment( Qt::AlignLeading | Qt::AlignVCenter ) ;
		label->setWordWrap( true ) ;

		auto r = new QHBoxLayout() ;

		r->addWidget( label,1 ) ;
		r->addWidget( w,1 ) ;

		return r ;
	} ;

	relabel( ui.label_8,"Time Interval Start Time(HH:MM:SS):",QObject::tr( "Start time (HH:MM:SS)" ) ) ;
	relabel( ui.label_9,"Time Interval End Time(HH:MM:SS):",QObject::tr( "End time (HH:MM:SS)" ) ) ;
	relabel( ui.label_7,"Chapters(Comma Separated):",QObject::tr( "Chapters (separated by commas)" ) ) ;

	ui.labelBDSetNewFileName->setAlignment( Qt::AlignLeading | Qt::AlignVCenter ) ;
	ui.labelBDSetNewFileName->setProperty( "modern","section" ) ;
	ui.labelBDSetNewFileName->setWordWrap( true ) ;

	ui.plainTextEditBD->setMaximumHeight( 96 ) ;

	setRole( ui.pbSetTimeIntervals,Role::Primary ) ;
	setRole( ui.pbCancelSetTimeInterval,Role::Secondary ) ;

	d->addWidget( ui.labelBDSetNewFileName ) ;
	d->addWidget( ui.plainTextEditBD ) ;
	d->addLayout( line( ui.label_8,ui.lineEditStartTimeInterval ) ) ;
	d->addLayout( line( ui.label_9,ui.lineEditEndTimeInterval ) ) ;
	bindTimeNormalize( ui.lineEditStartTimeInterval ) ;
	bindTimeNormalize( ui.lineEditEndTimeInterval ) ;
	d->addLayout( line( ui.label_7,ui.lineEditChapters ) ) ;
	d->addWidget( ui.cbSplitByChapters ) ;
	d->addSpacing( 4 ) ;
	d->addLayout( buttonRow( { ui.pbCancelSetTimeInterval,ui.pbSetTimeIntervals } ) ) ;
}

void buildPlaylistPage( Ui::MainWindow& ui,const std::function< int() >& retryFailed,const std::function< int() >& clearDone )
{
	ShellActions actions ;
	actions.retryPlaylistFailed = retryFailed ;
	actions.clearPlaylistDone = clearDone ;

	buildPlaylistPage( ui,actions ) ;
}

void buildPlaylistPage( Ui::MainWindow& ui,const ShellActions& actions )
{
	auto page = ui.tabPlayListDownloader ;

	ui.pbPLQuit->hide() ;
	ui.labelPLEnterUrl->setMaximumSize( 0,0 ) ;

	setRole( ui.pbPLPasteClipboard,Role::Icon,"clipboard-paste" ) ;
	setRole( ui.pbPlSubscription,Role::Icon,"bookmark" ) ;
	setRole( ui.pbPLGetList,Role::Secondary,"list" ) ;
	setRole( ui.pbPLDownload,Role::Primary,"download" ) ;
	setRole( ui.pbPLCancel,Role::Danger,"x" ) ;
	setRole( ui.pbPLChangeTableSize,Role::Ghost ) ;

	relabel( ui.pbPLChangeTableSize,"Hide",QObject::tr( "Hide controls" ) ) ;
	setRole( ui.pbPLRangeHistory,Role::Icon,"history" ) ;
	setRole( ui.pbPLOptionsHistory,Role::Icon,"history" ) ;
	setRole( ui.pbPLDownloadOptions,Role::Icon,"settings" ) ;
	setRole( ui.pbClearArchiveFile,Role::Icon,"eraser" ) ;

	relabel( ui.pbPLGetList,"Get List",QObject::tr( "Load playlist" ) ) ;
	relabel( ui.pbPLDownload,"Download",QObject::tr( "Download all" ) ) ;
	relabel( ui.labelPLEnterUrlRange,"Get List Options:",QObject::tr( "List options" ) ) ;
	relabel( ui.labelPLEnterOptions,"Download Options:",QObject::tr( "Options" ) ) ;
	relabel( ui.labelPLEngineName,"Engine Name:",QObject::tr( "Engine" ) ) ;

	hideWhenDisabled( ui.pbPLCancel ) ;

	auto m = pageLayout( page ) ;

	auto field = urlField( page,ui.lineEditPLUrl,QObject::tr( "Paste a playlist or channel link" ),
			       { ui.pbPLPasteClipboard,ui.pbPlSubscription,ui.pbPLGetList } ) ;

	// The download code hides only some of the controls, hide the whole bar with them
	showTogether( ui.pbPLPasteClipboard,field ) ;

	auto advanced = card( page ) ;
	auto a        = advancedLayout( advanced ) ;

	a->addWidget( formRow( advanced,ui.labelPLEngineName,{ ui.cbEngineTypePD } ) ) ;
	a->addWidget( formRow( advanced,ui.labelPLEnterOptions,{ ui.lineEditPLUrlOptions,ui.pbPLOptionsHistory,ui.pbPLDownloadOptions } ) ) ;
	a->addWidget( formRow( advanced,ui.labelPLEnterUrlRange,{ ui.lineEditPLDownloadRange,ui.pbPLRangeHistory,ui.pbClearArchiveFile } ) ) ;

	auto formats = formatBar( page,ui.lineEditPLUrlOptions,ui.cbEngineTypePD,ui.pbPLOptions,advanced ) ;

	styleTable( ui.tableWidgetPl ) ;

	RowCardActions rowActions ;
	rowActions.retry  = actions.retryPlaylistRow ;
	rowActions.open   = actions.openPlaylistRow ;
	rowActions.reveal = actions.revealPlaylistRow ;
	rowActions.remove = actions.removePlaylistRow ;
	rowActions.cancel = actions.cancelPlaylistRow ;

	installRowDelegate( ui.tableWidgetPl,rowActions ) ;
	bindDeleteKey( ui.tableWidgetPl ) ;
	emptyState( ui.tableWidgetPl,"list-video",QObject::tr( "No playlist loaded" ),
		    QObject::tr( "Paste a link above and press Load playlist." ) ) ;

	QPointer< QLineEdit > plUrl( ui.lineEditPLUrl ) ;
	QPointer< QPushButton > plGetList( ui.pbPLGetList ) ;

	QObject::connect( ui.lineEditPLUrl,&QLineEdit::returnPressed,page,[ plUrl,plGetList ](){

		if( plUrl && plGetList && plGetList->isEnabled() && !plUrl->text().trimmed().isEmpty() ){

			plGetList->click() ;
		}
	} ) ;

	ListBarConfig barCfg ;
	barCfg.firstItemRow     = 1 ;
	barCfg.exportList       = actions.exportPlaylistList ;
	barCfg.downloadSelected = actions.playlistDownloadSelected ;

	auto listBar = buildListToolbar( page,ui.tableWidgetPl,barCfg ) ;

	m->addLayout( header( QObject::tr( "Download a playlist" ),page,ui.tableWidgetPl,{ ui.pbPLChangeTableSize,ui.pbPLCancel,ui.pbPLDownload },actions.retryPlaylistFailed,actions.clearPlaylistDone ) ) ;
	m->addSpacing( 4 ) ;
	m->addWidget( field ) ;
	m->addWidget( formats ) ;
	m->addWidget( listBar ) ;
	m->addWidget( ui.tableWidgetPl,1 ) ;

	// Saved playlists (subscriptions)
	auto parent = ui.widgetPlDownloader ;
	auto s      = new QVBoxLayout( parent ) ;

	s->setContentsMargins( 32,28,32,24 ) ;
	s->setSpacing( 12 ) ;

	relabel( ui.labelPlSubscriptionUiName,"Ui Name",QObject::tr( "Name" ) ) ;
	relabel( ui.labelPlSubscriptionUrl,"Url",QObject::tr( "Link" ) ) ;

	setRole( ui.pbPlSubscriptionAdd,Role::Primary,"plus" ) ;
	setRole( ui.pbPlSubscriptionDone,Role::Secondary ) ;

	styleTable( ui.tableWidgetPlDownloaderSubscription,44 ) ;
	installPlainRows( ui.tableWidgetPlDownloaderSubscription ) ;

	s->addWidget( heading( QObject::tr( "Saved playlists" ),parent ) ) ;
	s->addWidget( ui.tableWidgetPlDownloaderSubscription,1 ) ;
	s->addWidget( formRow( parent,ui.labelPlSubscriptionUiName,{ ui.lineEditPlSubscriptionUiName } ) ) ;
	s->addWidget( formRow( parent,ui.labelPlSubscriptionUrl,{ ui.lineEditPlSubscriptionUrl } ) ) ;
	s->addWidget( formRow( parent,ui.labelPlSubscriptionListOptions,{ ui.lineEditPlSubscriptionGetListOptions } ) ) ;
	s->addLayout( buttonRow( { ui.pbPlSubscriptionDone,ui.pbPlSubscriptionAdd } ) ) ;

	closeOnEscape( fullPageOverlay( page,parent ),ui.pbPlSubscriptionDone ) ;
}
}
